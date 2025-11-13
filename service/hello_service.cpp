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

// Simple vSOME/IP Service for Android Automotive
// Service ID: 0x1234, Instance: 0x5678, Method: 0x0001

#include <vsomeip/vsomeip.hpp>
#include <chrono>
#include <thread>
#include <iostream>
#include <condition_variable>
#include <mutex>

#define SERVICE_ID 0x1234
#define INSTANCE_ID 0x5678
#define METHOD_ID 0x0001

class HelloService {
public:
    HelloService() : 
        app_(vsomeip::runtime::get()->create_application("HelloService")),
        is_registered_(false),
        running_(true) {}

    bool init() {
        // Initialize the application
        if (!app_->init()) {
            std::cerr << "ERROR: Failed to initialize vSOME/IP application" << std::endl;
            return false;
        }

        // Register state handler (called when app starts/stops)
        app_->register_state_handler(
            std::bind(&HelloService::on_state, this, std::placeholders::_1)
        );

        // Register message handler for the method
        app_->register_message_handler(
            SERVICE_ID,
            INSTANCE_ID,
            METHOD_ID,
            std::bind(&HelloService::on_message, this, std::placeholders::_1)
        );

        std::cout << "HelloService initialized successfully" << std::endl;
        std::cout << "Service ID: 0x" << std::hex << SERVICE_ID << std::endl;
        std::cout << "Instance ID: 0x" << std::hex << INSTANCE_ID << std::endl;
        std::cout << "Method ID: 0x" << std::hex << METHOD_ID << std::dec << std::endl;
        return true;
    }

    void start() {
        std::cout << "Starting vSOME/IP application..." << std::endl;
        app_->start();
    }

    void stop() {
        std::cout << "Stopping service..." << std::endl;
        running_ = false;
        app_->clear_all_handler();
        app_->stop_offer_service(SERVICE_ID, INSTANCE_ID);
        app_->stop();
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
                // Offer the service
                app_->offer_service(SERVICE_ID, INSTANCE_ID);
                std::cout << "Service offered and ready to receive requests!" << std::endl;
            }
        } else {
            is_registered_ = false;
        }
    }

    void on_message(const std::shared_ptr<vsomeip::message> &request) {
        std::shared_ptr<vsomeip::payload> payload = request->get_payload();
        
        std::string name;
        if (payload->get_length() > 0) {
            name = std::string(
                reinterpret_cast<const char*>(payload->get_data()), 
                payload->get_length()
            );
        } else {
            name = "Unknown";
        }

        std::cout << "\n=== Received Request ===" << std::endl;
        std::cout << "From client: " << name << std::endl;

        // Create response message
        std::string response = "Hello, " + name + "! Welcome to vSOME/IP on Android Automotive!";
        
        std::shared_ptr<vsomeip::message> resp = 
            vsomeip::runtime::get()->create_response(request);
        
        std::shared_ptr<vsomeip::payload> resp_payload = 
            vsomeip::runtime::get()->create_payload();
        
        std::vector<vsomeip::byte_t> data(response.begin(), response.end());
        resp_payload->set_data(data);
        resp->set_payload(resp_payload);

        // Send the response
        app_->send(resp);
        
        std::cout << "Sent response: " << response << std::endl;
        std::cout << "======================" << std::endl;
    }

    std::shared_ptr<vsomeip::application> app_;
    bool is_registered_;
    bool running_;
    std::mutex mutex_;
    std::condition_variable condition_;
};

int main(int argc, char** argv) {
    std::cout << "========================================" << std::endl;
    std::cout << "  vSOME/IP Hello Service for Android  " << std::endl;
    std::cout << "========================================" << std::endl;

    HelloService service;
    
    if (!service.init()) {
        std::cerr << "Failed to initialize service!" << std::endl;
        return EXIT_FAILURE;
    }

    std::thread service_thread([&service]() {
        service.start();
    });

    std::cout << "\nService running... Press Ctrl+C to stop." << std::endl;
    service.wait();

    service.stop();
    service_thread.join();

    std::cout << "Service stopped." << std::endl;
    return EXIT_SUCCESS;
}
