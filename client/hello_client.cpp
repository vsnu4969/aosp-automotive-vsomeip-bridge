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

// Simple vSOME/IP Client for Android Automotive
// Connects to Service ID: 0x1234, Instance: 0x5678, Method: 0x0001

#include <vsomeip/vsomeip.hpp>
#include <chrono>
#include <thread>
#include <iostream>
#include <condition_variable>
#include <mutex>

#define SERVICE_ID 0x1234
#define INSTANCE_ID 0x5678
#define METHOD_ID 0x0001

class HelloClient {
public:
    HelloClient() 
        : app_(vsomeip::runtime::get()->create_application("HelloClient")),
          is_registered_(false),
          service_available_(false),
          running_(true) {}

    bool init() {
        if (!app_->init()) {
            std::cerr << "ERROR: Failed to initialize vSOME/IP application" << std::endl;
            return false;
        }

        // Register state handler
        app_->register_state_handler(
            std::bind(&HelloClient::on_state, this, std::placeholders::_1)
        );

        // Register availability handler
        app_->register_availability_handler(
            SERVICE_ID, INSTANCE_ID,
            std::bind(&HelloClient::on_availability, this, 
                     std::placeholders::_1, std::placeholders::_2, std::placeholders::_3)
        );

        // Register message handler for responses
        app_->register_message_handler(
            SERVICE_ID,
            INSTANCE_ID,
            METHOD_ID,
            std::bind(&HelloClient::on_message, this, std::placeholders::_1)
        );

        std::cout << "HelloClient initialized successfully" << std::endl;
        std::cout << "Looking for Service ID: 0x" << std::hex << SERVICE_ID << std::endl;
        std::cout << "Instance ID: 0x" << std::hex << INSTANCE_ID << std::dec << std::endl;
        return true;
    }

    void start() {
        std::cout << "Starting vSOME/IP client application..." << std::endl;
        app_->start();
    }

    void stop() {
        std::cout << "Stopping client..." << std::endl;
        running_ = false;
        app_->clear_all_handler();
        app_->release_service(SERVICE_ID, INSTANCE_ID);
        app_->stop();
    }

    void send_request(const std::string& name) {
        if (!service_available_) {
            std::cout << "ERROR: Service not available. Cannot send request." << std::endl;
            return;
        }

        std::cout << "\n=== Sending Request ===" << std::endl;
        std::cout << "Name: " << name << std::endl;

        // Create request message
        std::shared_ptr<vsomeip::message> request = 
            vsomeip::runtime::get()->create_request();
        
        request->set_service(SERVICE_ID);
        request->set_instance(INSTANCE_ID);
        request->set_method(METHOD_ID);

        // Set payload (the name parameter)
        std::shared_ptr<vsomeip::payload> payload = 
            vsomeip::runtime::get()->create_payload();
        
        std::vector<vsomeip::byte_t> data(name.begin(), name.end());
        payload->set_data(data);
        request->set_payload(payload);

        // Send request
        app_->send(request);
        std::cout << "Request sent successfully!" << std::endl;
    }

    void wait() {
        std::unique_lock<std::mutex> lock(mutex_);
        while (running_) {
            condition_.wait_for(lock, std::chrono::milliseconds(100));
        }
    }

private:
    void on_state(vsomeip::state_type_e _state) {
        std::cout << "Application state changed: " << (_state == vsomeip::state_type_e::ST_REGISTERED ? "REGISTERED" : "DEREGISTERED") << std::endl;
        
        if (_state == vsomeip::state_type_e::ST_REGISTERED) {
            if (!is_registered_) {
                is_registered_ = true;
                // Request the service
                app_->request_service(SERVICE_ID, INSTANCE_ID);
                std::cout << "Requested service 0x" << std::hex << SERVICE_ID << ".0x" << INSTANCE_ID << std::dec << std::endl;
            }
        } else {
            is_registered_ = false;
        }
    }

    void on_availability(vsomeip::service_t service, 
                        vsomeip::instance_t instance, 
                        bool is_available) {
        std::cout << "\n*** Service Availability Changed ***" << std::endl;
        std::cout << "Service: 0x" << std::hex << service << std::endl;
        std::cout << "Instance: 0x" << std::hex << instance << std::dec << std::endl;
        std::cout << "Status: " << (is_available ? "AVAILABLE ✓" : "NOT AVAILABLE ✗") << std::endl;
        std::cout << "**********************************" << std::endl;
        
        service_available_ = is_available;
        
        if (is_available) {
            // Notify waiting thread
            condition_.notify_one();
        }
    }

    void on_message(const std::shared_ptr<vsomeip::message> &response) {
        std::shared_ptr<vsomeip::payload> payload = response->get_payload();
        
        std::string reply;
        if (payload->get_length() > 0) {
            reply = std::string(
                reinterpret_cast<const char*>(payload->get_data()), 
                payload->get_length()
            );
        } else {
            reply = "[Empty response]";
        }
        
        std::cout << "\n=== Received Response ===" << std::endl;
        std::cout << reply << std::endl;
        std::cout << "========================" << std::endl;
        
        // Signal to stop after receiving response
        running_ = false;
        condition_.notify_one();
    }

    std::shared_ptr<vsomeip::application> app_;
    bool is_registered_;
    bool service_available_;
    bool running_;
    std::mutex mutex_;
    std::condition_variable condition_;
};

int main(int argc, char** argv) {
    std::cout << "========================================" << std::endl;
    std::cout << "  vSOME/IP Hello Client for Android   " << std::endl;
    std::cout << "========================================" << std::endl;

    HelloClient client;
    
    if (!client.init()) {
        std::cerr << "Failed to initialize client!" << std::endl;
        return EXIT_FAILURE;
    }

    std::thread client_thread([&client]() {
        client.start();
    });

    // Wait for service to become available
    std::cout << "\nWaiting for service to become available..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(3));

    // Get name from command line or use default
    std::string name = (argc > 1) ? argv[1] : "AndroidAutomotive";
    client.send_request(name);

    // Wait for response
    client.wait();

    client.stop();
    client_thread.join();

    std::cout << "Client stopped." << std::endl;
    return EXIT_SUCCESS;
}
