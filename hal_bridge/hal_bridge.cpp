/*
 * Copyright (C) 2024 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

/*
 * HAL Bridge Service - Connects Vehicle HAL with vSOME/IP
 * 
 * This service monitors Vehicle HAL property 557087745 via polling
 * and forwards changes to vSOME/IP service, enabling Kotlin apps to
 * communicate with automotive ECUs.
 */

#include <vsomeip/vsomeip.hpp>
#include <android-base/logging.h>
#include <thread>
#include <chrono>
#include <memory>
#include <mutex>
#include <condition_variable>
#include <cstdlib>
#include <sstream>
#include <array>

// Property mapping
constexpr int32_t VENDOR_PROPERTY_ID = 557087745;  // 0x21400001

// vSOME/IP service configuration
constexpr vsomeip_v3::service_t SOMEIP_SERVICE_ID = 0x1234;
constexpr vsomeip_v3::instance_t SOMEIP_INSTANCE_ID = 0x5678;
constexpr vsomeip_v3::method_t SOMEIP_METHOD_ID = 0x0001;

// Helper to execute shell command and get output
std::string exec_command(const char* cmd) {
    std::array<char, 128> buffer;
    std::string result;
    std::unique_ptr<FILE, decltype(&pclose)> pipe(popen(cmd, "r"), pclose);
    if (!pipe) {
        LOG(ERROR) << "Failed to execute command: " << cmd;
        return "";
    }
    while (fgets(buffer.data(), buffer.size(), pipe.get()) != nullptr) {
        result += buffer.data();
    }
    return result;
}

class HalBridge {
private:
    std::shared_ptr<vsomeip_v3::application> vsomeip_app_;
    
    std::mutex mutex_;
    std::condition_variable condition_;
    bool service_available_ = false;
    bool running_ = true;
    
    std::string last_property_value_;
    std::string last_written_value_;  // Track what we wrote to avoid loop
    std::string last_response_;
    bool has_response_ = false;

public:
    HalBridge() {
        LOG(INFO) << "HAL Bridge initializing...";
    }
    
    ~HalBridge() {
        stop();
    }
    
    bool init() {
        // Initialize vSOME/IP
        vsomeip_app_ = vsomeip_v3::runtime::get()->create_application("HalBridge");
        if (!vsomeip_app_->init()) {
            LOG(ERROR) << "Failed to initialize vSOME/IP application";
            return false;
        }
        
        // Register state handler
        vsomeip_app_->register_state_handler(
            std::bind(&HalBridge::on_state, this, std::placeholders::_1));
        
        // Register availability handler
        vsomeip_app_->register_availability_handler(
            SOMEIP_SERVICE_ID, SOMEIP_INSTANCE_ID,
            std::bind(&HalBridge::on_availability, this,
                     std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
        
        // Register message handler for responses
        vsomeip_app_->register_message_handler(
            SOMEIP_SERVICE_ID, SOMEIP_INSTANCE_ID, SOMEIP_METHOD_ID,
            std::bind(&HalBridge::on_message, this, std::placeholders::_1));
        
        // Request service
        vsomeip_app_->request_service(SOMEIP_SERVICE_ID, SOMEIP_INSTANCE_ID);
        
        LOG(INFO) << "HAL Bridge initialized successfully";
        LOG(INFO) << "Mapping Vehicle Property " << VENDOR_PROPERTY_ID 
                  << " <-> SOME/IP Service 0x" << std::hex << SOMEIP_SERVICE_ID;
        return true;
    }
    
    void run() {
        LOG(INFO) << "HAL Bridge running...";
        LOG(INFO) << "Monitor Vehicle HAL property changes and forward to vSOME/IP";
        
        // Start vSOME/IP
        std::thread vsomeip_thread([this]() {
            vsomeip_app_->start();
        });
        
        // Wait for service availability
        {
            std::unique_lock<std::mutex> lock(mutex_);
            condition_.wait_for(lock, std::chrono::seconds(5), 
                              [this] { return service_available_ || !running_; });
        }
        
        if (service_available_) {
            LOG(INFO) << "Bridge operational - VHAL <-> vSOME/IP connected";
            
            // Start monitoring thread
            std::thread monitor_thread([this]() {
                monitorVehicleProperty();
            });
            
            monitor_thread.join();
        } else {
            LOG(WARNING) << "vSOME/IP service not available yet, will retry...";
        }
        
        vsomeip_thread.join();
    }
    
    void stop() {
        LOG(INFO) << "Stopping HAL Bridge...";
        running_ = false;
        condition_.notify_all();
        
        if (vsomeip_app_) {
            vsomeip_app_->stop();
        }
    }

private:
    void on_state(vsomeip_v3::state_type_e state) {
        if (state == vsomeip_v3::state_type_e::ST_REGISTERED) {
            LOG(INFO) << "vSOME/IP application REGISTERED";
        }
    }
    
    void on_availability(vsomeip_v3::service_t service,
                        vsomeip_v3::instance_t instance,
                        bool is_available) {
        LOG(INFO) << "Service [" << std::hex << service << "." << instance 
                  << "] is " << (is_available ? "AVAILABLE" : "NOT AVAILABLE");
        
        std::lock_guard<std::mutex> lock(mutex_);
        service_available_ = is_available;
        condition_.notify_one();
    }
    
    void on_message(const std::shared_ptr<vsomeip_v3::message>& response) {
        std::shared_ptr<vsomeip_v3::payload> payload = response->get_payload();
        
        if (payload->get_length() > 0) {
            std::string response_str(
                reinterpret_cast<const char*>(payload->get_data()),
                payload->get_length());
            
            LOG(INFO) << "Received vSOME/IP response: " << response_str;
            
            // Update Vehicle HAL property with response
            updateVehicleProperty(response_str);
        }
    }
    
    void updateVehicleProperty(const std::string& value) {
        // Set Vehicle HAL property via dumpsys
        std::stringstream cmd;
        cmd << "dumpsys android.hardware.automotive.vehicle.IVehicle/default "
            << "--set " << VENDOR_PROPERTY_ID << " -s \"" << value << "\" 2>/dev/null";
        
        std::string result = exec_command(cmd.str().c_str());
        
        if (result.find("Set") != std::string::npos || result.find("property") != std::string::npos) {
            last_written_value_ = value;  // Track what we wrote
            LOG(INFO) << "Updated Vehicle HAL property " << VENDOR_PROPERTY_ID;
        } else {
            LOG(WARNING) << "Failed to update Vehicle HAL property";
        }
    }
    
    void monitorVehicleProperty() {
        LOG(INFO) << "Started monitoring Vehicle HAL property " << VENDOR_PROPERTY_ID;
        LOG(INFO) << "Polling Vehicle HAL every 1 second for changes...";
        
        while (running_) {
            // Query Vehicle HAL property via dumpsys
            std::stringstream cmd;
            cmd << "dumpsys android.hardware.automotive.vehicle.IVehicle/default "
                << "--get " << VENDOR_PROPERTY_ID << " 2>/dev/null";
            
            std::string output = exec_command(cmd.str().c_str());
            
            if (!output.empty()) {
                // Parse output to extract string value
                // Format: stringValue: value_here}
                size_t string_pos = output.find("stringValue: ");
                if (string_pos != std::string::npos) {
                    string_pos += 13; // Skip 'stringValue: '
                    size_t end_pos = output.find("}", string_pos);
                    
                    if (end_pos != std::string::npos) {
                        std::string value = output.substr(string_pos, end_pos - string_pos);
                        
                        // Skip if this is the value we just wrote (avoid feedback loop)
                        if (value == last_written_value_) {
                            continue;
                        }
                        
                        // Check if value changed
                        if (value != last_property_value_ && !value.empty()) {
                            last_property_value_ = value;
                            LOG(INFO) << "Vehicle HAL property changed: " << value;
                            
                            if (service_available_) {
                                sendToVSomeIP(value);
                            } else {
                                LOG(WARNING) << "vSOME/IP service not available, buffering value";
                            }
                        }
                    }
                }
                
                // Also check for int32 values
                size_t int_pos = output.find("int32Values: [");
                if (int_pos != std::string::npos && string_pos == std::string::npos) {
                    int_pos += 14; // Skip 'int32Values: ['
                    size_t end_pos = output.find("]", int_pos);
                    
                    if (end_pos != std::string::npos) {
                        std::string value = output.substr(int_pos, end_pos - int_pos);
                        // Remove spaces
                        value.erase(std::remove(value.begin(), value.end(), ' '), value.end());
                        
                        if (value != last_property_value_ && !value.empty()) {
                            last_property_value_ = value;
                            LOG(INFO) << "Vehicle HAL property changed (int): " << value;
                            
                            if (service_available_) {
                                sendToVSomeIP(value);
                            }
                        }
                    }
                }
            }
            
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
    }
    
    void sendToVSomeIP(const std::string& data) {
        auto request = vsomeip_v3::runtime::get()->create_request();
        request->set_service(SOMEIP_SERVICE_ID);
        request->set_instance(SOMEIP_INSTANCE_ID);
        request->set_method(SOMEIP_METHOD_ID);
        
        auto payload = vsomeip_v3::runtime::get()->create_payload();
        std::vector<vsomeip_v3::byte_t> payload_data(data.begin(), data.end());
        payload->set_data(payload_data);
        request->set_payload(payload);
        
        vsomeip_app_->send(request);
        
        LOG(INFO) << "Sent to vSOME/IP: " << data;
    }
};

// Signal handling
static HalBridge* g_bridge = nullptr;

void signalHandler(int signal) {
    if (g_bridge) {
        g_bridge->stop();
    }
}

int main(int argc, char* argv[]) {
    android::base::InitLogging(argv, android::base::LogdLogger());
    
    LOG(INFO) << "=== HAL Bridge Service ===";
    LOG(INFO) << "Bridging Vehicle HAL Property " << VENDOR_PROPERTY_ID 
              << " <-> vSOME/IP Service 0x" << std::hex << SOMEIP_SERVICE_ID;
    LOG(INFO) << "";
    LOG(INFO) << "Test with Kotlin app or dumpsys:";
    LOG(INFO) << "  Set: dumpsys android.hardware.automotive.vehicle.IVehicle/default \\";
    LOG(INFO) << "       --set " << std::dec << VENDOR_PROPERTY_ID << " -s \"TestValue\"";
    LOG(INFO) << "  Get: dumpsys android.hardware.automotive.vehicle.IVehicle/default \\";
    LOG(INFO) << "       --get " << VENDOR_PROPERTY_ID;
    LOG(INFO) << "";
    
    HalBridge bridge;
    g_bridge = &bridge;
    
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);
    
    if (!bridge.init()) {
        LOG(ERROR) << "Failed to initialize HAL Bridge";
        return 1;
    }
    
    bridge.run();
    
    LOG(INFO) << "HAL Bridge stopped";
    return 0;
}
