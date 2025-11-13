# vSOME/IP Integration Package List
# Add this to your device's car.mk file (or device.mk if car.mk doesn't exist)
# Location: device/<vendor>/<device>/car.mk
#
# This configuration includes all necessary vSOME/IP libraries and services
# for Android Automotive integration

# vSOME/IP Libraries and Services
# Note: All these libraries are already available in AOSP 15 at external/sdv/vsomeip/
PRODUCT_PACKAGES += \
    libvsomeip3 \
    libvsomeip3-cfg \
    libvsomeip3-sd \
    libvsomeip3-e2e \
    hello_someip_service \
    hello_someip_client \
    hal_bridge \
    vsomeip-service.json \
    vsomeip-client.json \
    vsomeip-hal-bridge.json \
    vsomeip-vhal.json

# Library Descriptions:
# - libvsomeip3: Core vSOME/IP library (required)
# - libvsomeip3-cfg: Configuration file handling (required)
# - libvsomeip3-sd: Service discovery functionality (required)
# - libvsomeip3-e2e: End-to-end protection for safety-critical communication (optional but recommended)
#
# Services:
# - hello_someip_service: Demo vSOME/IP service (routing manager)
# - hello_someip_client: Test client for direct vSOME/IP testing
# - hal_bridge: Bridge service connecting Vehicle HAL to vSOME/IP
#
# Configuration Files:
# - vsomeip-service.json: Configuration for hello_someip_service
# - vsomeip-client.json: Configuration for hello_someip_client
# - vsomeip-hal-bridge.json: Configuration for hal_bridge
# - vsomeip-vhal.json: Reference configuration (optional)
