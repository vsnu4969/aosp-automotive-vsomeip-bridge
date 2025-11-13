# Android Automotive vSOME/IP Integration

Integration code to connect Android Automotive apps with vehicle ECUs using the SOME/IP protocol through vSOME/IP.

## Overview

This project enables Android apps to communicate with automotive ECUs using standard Android APIs (CarPropertyManager). The integration bridges Vehicle HAL properties to vSOME/IP services, handling protocol translation automatically.

**Features:**
- Uses standard Android CarPropertyManager API
- Industry-standard SOME/IP protocol (AUTOSAR)
- Hardware-agnostic implementation
- Service discovery and request/response patterns
- Works over localhost, Ethernet, or CAN bus

## Architecture

SOME/IP is an AUTOSAR standard protocol for automotive service-oriented communication. vSOME/IP is COVESA's open-source implementation providing service discovery, request/response, and publish/subscribe patterns.

### System Architecture

```
┌─────────────────────────────────────────────────────────────────┐
│                    ANDROID AUTOMOTIVE DEVICE                    │
├─────────────────────────────────────────────────────────────────┤
│                                                                 │
│  ┌──────────────────────────────────────────────────┐          │
│  │  Android App (Kotlin/Java)                       │          │
│  │  Uses: CarPropertyManager API                    │          │
│  │  Property: 557087745 (vendor extension)          │          │
│  └──────────────────┬───────────────────────────────┘          │
│                     │ Standard AOSP API                         │
│  ┌──────────────────▼───────────────────────────────┐          │
│  │  Vehicle HAL (HIDL/AIDL)                         │          │
│  │  Manages vehicle properties                      │          │
│  └──────────────────┬───────────────────────────────┘          │
│                     │ Polling (1 second interval)               │
│  ┌──────────────────▼───────────────────────────────┐          │
│  │  hal_bridge (vSOME/IP Client)                    │          │
│  │  - Monitors HAL property changes                 │          │
│  │  - Sends vSOME/IP requests                       │          │
│  │  - Writes responses back to HAL                  │          │
│  └──────────────────┬───────────────────────────────┘          │
│                     │ vSOME/IP Protocol                         │
│  ┌──────────────────▼───────────────────────────────┐          │
│  │  hello_someip_service                            │          │
│  │  - Routing Manager (first to start)              │          │
│  │  - Service ID: 0x1234, Instance: 0x5678          │          │
│  │  - Demo: Creates greeting messages               │          │
│  └──────────────────────────────────────────────────┘          │
│                                                                 │
└─────────────────────────────────────────────────────────────────┘
                              │
                              │ Ethernet/CAN (Optional)
                              ▼
                    ┌────────────────────┐
                    │  External ECU      │
                    │  (Production)      │
                    └────────────────────┘
```

### Communication Flow

1. **App writes value** → Android app uses `CarPropertyManager.setProperty(557087745, "Alice")`
2. **HAL update** → Vehicle HAL stores the value
3. **Bridge detects** → hal_bridge polls HAL every second, detects change
4. **vSOME/IP request** → Bridge sends request to vSOME/IP service with payload "Alice"
5. **Service processes** → Service creates response: "Hello, Alice! Welcome to vSOME/IP on Android Automotive!"
6. **Response received** → Bridge receives response via vSOME/IP
7. **HAL update** → Bridge writes response back to Vehicle HAL property
8. **App reads** → App reads property, gets the response

### Polling Implementation

Current implementation uses 1-second polling:

- Works with any Vehicle HAL implementation
- No HAL modifications required
- Suitable for most automotive use cases
- Easy to understand and debug
- Adds approximately 1 second latency (configurable)

For lower latency in production systems:

- Reduce polling interval (100ms minimum)
- Implement HAL property subscriptions
- Use vSOME/IP events for high-frequency data

## Project Components

### 1. hello_someip_service

The vSOME/IP service that handles requests. In this demo, it's a simple greeting service, but in production, this would be replaced by actual ECU services that control hardware.

**Location:** `service/hello_service.cpp`  
**Binary:** `/vendor/bin/hello_someip_service`  
**Config:** `/vendor/etc/vsomeip/vsomeip-service.json`

**Key Features:**
- Acts as routing manager (first vSOME/IP component to start)
- Service ID: 0x1234, Instance: 0x5678, Method: 0x0001
- Handles incoming requests and sends responses
- Demonstrates basic request/response pattern

### 2. hal_bridge

The bridge service that connects Vehicle HAL to vSOME/IP. This is the core component that makes the integration work.

**Location:** `hal_bridge/hal_bridge.cpp`  
**Binary:** `/vendor/bin/hal_bridge`  
**Config:** `/vendor/etc/vsomeip/vsomeip-hal-bridge.json`

**Key Features:**
- Polls Vehicle HAL property 557087745 every second
- Detects value changes and forwards to vSOME/IP
- Receives vSOME/IP responses and updates HAL
- Prevents feedback loops with last-write tracking
- Runs as vSOME/IP client (connects to routing manager)

### 3. hello_someip_client (Optional)

A standalone test client for direct vSOME/IP communication without going through Vehicle HAL.

**Location:** `client/hello_client.cpp`  
**Binary:** `/vendor/bin/hello_someip_client`  
**Config:** `/vendor/etc/vsomeip/vsomeip-client.json`

**Use Cases:**
- Testing vSOME/IP service independently
- Debugging service availability
- Verifying service responses before HAL integration

## Integration Prerequisites

### Required AOSP Components

This integration requires AOSP 15 or later. vSOME/IP libraries are included in the AOSP source tree.

**vSOME/IP Libraries** (Location: `external/sdv/vsomeip/`)

- `libvsomeip3` - Core library
- `libvsomeip3-cfg` - Configuration support
- `libvsomeip3-sd` - Service discovery
- `libvsomeip3-e2e` - End-to-end protection

**Vehicle HAL Service**

- Service: `android.hardware.automotive.vehicle.IVehicle/default`
- Supports vendor properties (IDs starting with 0x21400000)

**SELinux Policy**

- Reference policy files provided in `sepolicy/` folder
- Copy to: `device/<vendor>/<device>/sepolicy/vendor/`

### SELinux Policy Setup

This repository includes **complete, tested SELinux policy files** in the `sepolicy/` folder. You need to copy three files:

#### 1. hal_vsomeip_default.te
Defines the security domain and permissions for vSOME/IP services.

**Copy from:** `sepolicy/hal_vsomeip_default.te`  
**Copy to:** `device/<vendor>/<device>/sepolicy/vendor/hal_vsomeip_default.te`

This file includes:
- Network access permissions (UDP sockets for SOME/IP)
- File access for /data/vsomeip (Unix domain sockets)
- Configuration file reading permissions
- dumpsys execution for hal_bridge

#### 2. file_contexts
Maps binary paths to SELinux contexts.

**Copy from:** `sepolicy/file_contexts`  
**Copy to:** `device/<vendor>/<device>/sepolicy/vendor/file_contexts`  
**Or append to existing file_contexts if it already exists**

This marks:
- `/vendor/bin/hello_someip_service` and `/vendor/bin/hal_bridge` as executables
- `/data/vsomeip/` directory for vSOME/IP IPC

#### 3. file.te
Defines the vsomeip_data_file type.

**Copy from:** `sepolicy/file.te`  
**Copy to:** `device/<vendor>/<device>/sepolicy/vendor/file.te`  
**Or append to existing file.te if it already exists**

**Quick Copy Commands:**
```bash
# From your AOSP root directory
cd device/<vendor>/<device>

# Create sepolicy directory if it doesn't exist
mkdir -p sepolicy/vendor

# Copy the policy files
cp /path/to/aosp-automotive-vsomeip-bridge/sepolicy/hal_vsomeip_default.te sepolicy/vendor/
cp /path/to/aosp-automotive-vsomeip-bridge/sepolicy/file.te sepolicy/vendor/
cp /path/to/aosp-automotive-vsomeip-bridge/sepolicy/file_contexts sepolicy/vendor/

# If file_contexts or file.te already exist, append instead:
cat /path/to/aosp-automotive-vsomeip-bridge/sepolicy/file_contexts >> sepolicy/vendor/file_contexts
cat /path/to/aosp-automotive-vsomeip-bridge/sepolicy/file.te >> sepolicy/vendor/file.te
```

## Building the Project

### Step 1: Copy Files to Your AOSP Source Tree

```bash
cd ~/AOSP_SOURCE
cp -r /path/to/aosp-automotive-vsomeip-bridge vendor/<your_vendor>/<device>/vsomeip_integration
```

### Step 2: Update Your Device Configuration File

Add the following to your `device/<vendor>/<device>/car.mk` (or `device.mk`):

```makefile
# vSOME/IP Integration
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
```

Reference: See `reference/car.mk` for detailed descriptions.

### Step 3: Verify vSOME/IP Libraries

```bash
ls external/sdv/vsomeip/
```

vSOME/IP is included in AOSP 15 and later.

### Step 4: Build

```bash
cd ~/AOSP_SOURCE
source build/envsetup.sh
lunch <your_device_target>

# Build components
m hello_someip_service hello_someip_client hal_bridge -j$(nproc)

# Or build vendor image
make vendorimage -j$(nproc)
```

### Step 5: Flash to Device

```bash
adb reboot bootloader
fastboot flash vendor vendor.img
fastboot reboot
```

## Configuration

### vSOME/IP Configuration Files

All configuration files are JSON-based and located in `config/`:

#### 1. vsomeip-service.json (Routing Manager)

```json
{
    "unicast": "127.0.0.1",
    "applications": [
        {
            "name": "HelloService",
            "id": "0x4001"
        }
    ],
    "services": [
        {
            "service": "0x1234",
            "instance": "0x5678",
            "unreliable": "30509"
        }
    ],
    "routing": "HelloService",
    "service-discovery": {
        "enable": "true",
        "multicast": "224.0.0.1",
        "port": "30490"
    }
}
```

**Key Settings:**
- `routing`: Specifies this as the routing manager
- `unicast`: Device IP (127.0.0.1 for localhost, change for network)
- `services`: Service definitions with ports
- `service-discovery`: Multicast settings for automatic discovery

#### 2. vsomeip-hal-bridge.json (Client)

```json
{
    "unicast": "127.0.0.1",
    "applications": [
        {
            "name": "HalBridge",
            "id": "0x4433"
        }
    ],
    "clients": [
        {
            "service": "0x1234",
            "instance": "0x5678",
            "unreliable": ["30509"]
        }
    ],
    "routing": "HelloService"
}
```

**Key Settings:**
- `routing`: Points to the routing manager
- `clients`: Services this client will connect to
- `unicast`: Must match network configuration

### Vehicle HAL Property Configuration

The bridge uses **vendor property 557087745** (0x21400001):

```cpp
// Property ID calculation
0x21400000 (VehiclePropertyGroup:VENDOR base)
+ 0x0001 (your property offset)
= 0x21400001 (557087745 decimal)
```

**To use different properties:**
1. Edit `hal_bridge/hal_bridge.cpp`
2. Change `VENDOR_PROPERTY_ID` constant
3. Rebuild `hal_bridge`

**To add multiple properties:**
1. Create multiple bridge instances (copy hal_bridge)
2. Each monitors a different property ID
3. Each connects to different vSOME/IP services

## Using in Android Apps

### Step 1: Add Permissions

Add to `AndroidManifest.xml`:

```xml
<uses-permission android:name="android.car.permission.CAR_VENDOR_EXTENSION"/>
```

### Step 2: Access Vehicle Property

```kotlin
import android.car.Car
import android.car.hardware.property.CarPropertyManager
import android.car.VehiclePropertyIds
import android.util.Log

class VsomeipActivity : AppCompatActivity() {
    private lateinit var car: Car
    private lateinit var carPropertyManager: CarPropertyManager
    
    companion object {
        const val VSOMEIP_PROPERTY = 557087745  // 0x21400001
        const val TAG = "VsomeipDemo"
    }
    
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        
        // Initialize Car API
        car = Car.createCar(this)
        carPropertyManager = car.getCarManager(Car.PROPERTY_SERVICE) as CarPropertyManager
        
        // Register for property changes
        carPropertyManager.registerCallback(
            propertyCallback,
            VSOMEIP_PROPERTY,
            CarPropertyManager.SENSOR_RATE_ONCHANGE
        )
    }
    
    private val propertyCallback = object : CarPropertyManager.CarPropertyEventCallback {
        override fun onChangeEvent(value: CarPropertyValue<*>) {
            if (value.propertyId == VSOMEIP_PROPERTY) {
                val response = value.value as String
                Log.d(TAG, "Received from vSOME/IP: $response")
                runOnUiThread {
                    // Update UI with response
                    textView.text = response
                }
            }
        }
        
        override fun onErrorEvent(propId: Int, zone: Int) {
            Log.e(TAG, "Property error: $propId")
        }
    }
    
    private fun sendToVsomeip(message: String) {
        try {
            carPropertyManager.setProperty(
                String::class.java,
                VSOMEIP_PROPERTY,
                0,  // area ID
                message
            )
            Log.d(TAG, "Sent to vSOME/IP: $message")
        } catch (e: Exception) {
            Log.e(TAG, "Failed to set property", e)
        }
    }
    
    // Example: Button click sends message
    private fun onSendButtonClick() {
        val name = editText.text.toString()
        sendToVsomeip(name)
    }
    
    override fun onDestroy() {
        super.onDestroy()
        carPropertyManager.unregisterCallback(propertyCallback)
        car.disconnect()
    }
}
```

### Complete Example Flow

```kotlin
// 1. User enters "Alice" in EditText
// 2. Button clicked
sendToVsomeip("Alice")

// 3. Behind the scenes:
//    - CarPropertyManager writes to HAL property 557087745
//    - hal_bridge detects change in next poll cycle
//    - hal_bridge sends vSOME/IP request
//    - hello_someip_service processes request
//    - Service responds with greeting
//    - hal_bridge writes response to HAL
//    - CarPropertyManager notifies callback

// 4. Callback receives response (1-2 seconds later)
override fun onChangeEvent(value: CarPropertyValue<*>) {
    // value.value = "Hello, Alice! Welcome to vSOME/IP on Android Automotive!"
    updateUI(value.value as String)
}
```

## Testing and Verification

### 1. Verify Services are Running

```bash
adb root
adb shell ps -A | grep -E "hello_someip_service|hal_bridge"
```

Expected output:
```
system    1234  1  12345678  12345 0  S hello_someip_service
system    1235  1  12345678  12345 0  S hal_bridge
```

### 2. Test via ADB Command Line

```bash
# Set a value
adb shell "su -c 'dumpsys android.hardware.automotive.vehicle.IVehicle/default --set 557087745 -s \"TestUser\"'"

# Wait 2-3 seconds for round trip
sleep 3

# Get the response
adb shell "su -c 'dumpsys android.hardware.automotive.vehicle.IVehicle/default --get 557087745'"
```

Expected output:
```
value: {
    int32Values: []
    floatValues: []
    int64Values: []
    stringValue: "Hello, TestUser! Welcome to vSOME/IP on Android Automotive!"
    ...
}
```

### 3. Test vSOME/IP Service Directly

```bash
adb shell
su
export VSOMEIP_CONFIGURATION=/vendor/etc/vsomeip/vsomeip-client.json
/vendor/bin/hello_someip_client "DirectTest"
```

Expected output:
```
========================================
  vSOME/IP Hello Client for Android
========================================
HelloClient initialized successfully
*** Service Availability Changed ***
Service: 0x1234
Instance: 0x5678
Status: AVAILABLE ✓
=== Sending Request ===
Name: DirectTest
=== Received Response ===
Hello, DirectTest! Welcome to vSOME/IP on Android Automotive!
```

### 4. Monitor Logs

```bash
# View all vSOME/IP related logs
adb logcat | grep -iE "someip|hal_bridge|vsomeip"

# View only service logs
adb logcat | grep HelloService

# View only bridge logs
adb logcat | grep HalBridge
```

## Adapting for Production ECUs

### Connecting to External ECUs

To communicate with real ECUs over Ethernet instead of localhost:

#### 1. Network Configuration

```bash
# On your Android device
adb shell
ip addr add 192.168.1.100/24 dev eth0
ip link set eth0 up
ip route add 224.0.0.0/4 dev eth0  # Multicast routing
```

#### 2. Update vSOME/IP Configuration

**vsomeip-service.json:**
```json
{
    "unicast": "192.168.1.100",  // Android device IP
    "netmask": "255.255.255.0",
    "service-discovery": {
        "enable": "true",
        "multicast": "224.0.0.1",
        "port": "30490",
        "interface": "eth0"
    }
}
```

**vsomeip-hal-bridge.json:**
```json
{
    "unicast": "192.168.1.100",  // Same as service
    "netmask": "255.255.255.0"
}
```

#### 3. ECU Service Configuration

On your ECU (or another Android device for testing):

```json
{
    "unicast": "192.168.1.50",  // ECU IP
    "netmask": "255.255.255.0",
    "applications": [
        {
            "name": "ActualECUService",
            "id": "0x5001"
        }
    ],
    "services": [
        {
            "service": "0x1234",
            "instance": "0x5678",
            "unreliable": "30509"
        }
    ],
    "routing": "ActualECUService",
    "service-discovery": {
        "enable": "true",
        "multicast": "224.0.0.1",
        "port": "30490",
        "interface": "eth0"
    }
}
```

#### 4. Restart Services

```bash
adb shell
stop hal_bridge
stop hello_someip_service
# Push updated configs if needed
adb push config/vsomeip-service.json /vendor/etc/vsomeip/
adb push config/vsomeip-hal-bridge.json /vendor/etc/vsomeip/
start hello_someip_service
sleep 2
start hal_bridge
```

### Implementing Real ECU Services

Replace `hello_someip_service` with actual hardware control:

```cpp
// Example: HVAC Temperature Control Service
void HvacService::on_message(const std::shared_ptr<vsomeip::message> &request) {
    auto payload = request->get_payload();
    
    // Parse request (e.g., set temperature to 22°C)
    int target_temp = parse_temperature(payload);
    
    // Control actual hardware
    int fd = open("/dev/i2c-1", O_RDWR);
    ioctl(fd, I2C_SLAVE, HVAC_CONTROLLER_ADDRESS);
    uint8_t cmd[] = {SET_TEMPERATURE, target_temp};
    write(fd, cmd, sizeof(cmd));
    close(fd);
    
    // Read back actual temperature
    int actual_temp = read_temperature_sensor();
    
    // Send response with actual value
    std::string response = std::to_string(actual_temp);
    send_response(request, response);
}
```

## Troubleshooting

### Services Not Starting

**Check service status:**
```bash
adb shell getprop init.svc.hello_someip_service
adb shell getprop init.svc.hal_bridge
```

**If stopped, check logs:**
```bash
adb logcat -d | grep -i "someip\|hal_bridge"
```

**Common issues:**
- SELinux denial → Check `adb shell dmesg | grep denied`
- Missing config file → Verify `/vendor/etc/vsomeip/*.json` exists
- Port conflicts → Another service using UDP 30490 or 30509

### No Response from vSOME/IP

**Verify service discovery:**
```bash
adb shell tcpdump -i any -n udp port 30490
# Should see multicast packets on 224.0.0.1
```

**Check routing manager:**
```bash
# Only hello_someip_service should be routing manager
adb shell "ps -A | grep hello_someip"
```

**Verify /data/vsomeip permissions:**
```bash
adb shell ls -ld /data/vsomeip
# Should be: drwxrwx--- 2 system system
```

### Vehicle HAL Property Issues

**Test HAL directly:**
```bash
# Check if HAL supports the property
adb shell "dumpsys android.hardware.automotive.vehicle.IVehicle/default --list"

# Try setting property
adb shell "dumpsys android.hardware.automotive.vehicle.IVehicle/default --set 557087745 -s 'test'"
```

**If permission denied:**
- Check SELinux policy for `hal_vsomeip_default` domain
- Verify user is `system` in .rc file
- Check Car API permissions in app manifest

### Network Issues with External ECUs

**Verify network connectivity:**
```bash
# From Android device
adb shell ping 192.168.1.50  # ECU IP

# Check multicast routing
adb shell ip route | grep 224
```

**Monitor vSOME/IP traffic:**
```bash
# Service discovery
adb shell tcpdump -i eth0 -n udp port 30490

# Service communication
adb shell tcpdump -i eth0 -n udp port 30509
```

**Common issues:**
- No multicast route → Add `ip route add 224.0.0.0/4 dev eth0`
- Firewall blocking → Check iptables rules
- Wrong network interface → Update "interface" in JSON config

## Project Structure

```
aosp-automotive-vsomeip-bridge/
├── LICENSE                          # Apache 2.0 License
├── README.md                        # This file - complete integration guide
├── VERIFICATION.md                  # Verification checklist
├── SUMMARY.md                       # Changes summary
├── UPDATE_NOTES.md                  # Update notes
├── reference/
│   └── car.mk                       # Complete PRODUCT_PACKAGES reference
├── sepolicy/
│   ├── hal_vsomeip_default.te       # SELinux policy for vSOME/IP services
│   ├── file_contexts                # SELinux file context mappings
│   └── file.te                      # SELinux file type definitions
├── service/
│   ├── hello_service.cpp            # vSOME/IP service implementation
│   ├── hello_someip_service.rc      # Init script (critical, class: hal)
│   └── Android.bp                   # Build configuration
├── hal_bridge/
│   ├── hal_bridge.cpp               # Vehicle HAL ↔ vSOME/IP bridge
│   ├── hal_bridge.rc                # Init script (class: late_start)
│   └── Android.bp                   # Build configuration
├── client/
│   ├── hello_client.cpp             # Standalone test client
│   ├── hello_someip_client.rc       # Init script (disabled by default)
│   └── Android.bp                   # Build configuration
└── config/
    ├── vsomeip-service.json         # Service config (routing manager)
    ├── vsomeip-hal-bridge.json      # Bridge config (client)
    ├── vsomeip-client.json          # Test client config
    ├── vsomeip-vhal.json            # Reference config (unused)
    └── Android.bp                   # Config installation rules
```

**Reference Files (Ready to Use!):**
- **`reference/car.mk`** - Copy/paste this into your device's car.mk
- **`sepolicy/hal_vsomeip_default.te`** - Complete SELinux policy
- **`sepolicy/file_contexts`** - SELinux context mappings
- **`sepolicy/file.te`** - File type definitions

These reference files are production-tested and ready to use as-is!

## Important Implementation Details

### Service Startup Order

The system uses Android init service classes to ensure correct startup:

```
Init Class    Service                  Role
─────────────────────────────────────────────────────────────
hal           hello_someip_service     Routing Manager (first)
late_start    hal_bridge               Client (after routing manager)
```

**Why this matters:** vSOME/IP requires exactly ONE routing manager per system. The service must initialize and offer services before clients connect.

### Feedback Loop Prevention

The hal_bridge tracks `last_written_value_` to prevent infinite loops:

```cpp
// Without this check, writing a response would trigger another poll detection
if (value == last_written_value_) {
    continue;  // Skip, this is what we just wrote
}
```

### Critical Service Marking

The service is marked `critical` in the .rc file:

```
service hello_someip_service ...
    critical
```

This means if the service crashes, Android will attempt to restart it automatically.

## Extending the Integration

### Adding New Services

1. **Define service IDs** (must be unique):
```cpp
#define SERVICE_ID 0x2000      // Your service ID
#define INSTANCE_ID 0x0001     // Your instance ID
#define METHOD_ID 0x0100       // Your method ID
```

2. **Create service** based on `hello_service.cpp` template

3. **Update configuration** with new service definition

4. **Create dedicated bridge** or extend hal_bridge for new property

### Supporting Multiple Properties

Create multiple bridge instances:

```bash
# Copy hal_bridge
cp hal_bridge/hal_bridge.cpp hal_bridge/door_bridge.cpp

# Modify property ID and service ID
# Update Android.bp to build door_bridge
# Create door_bridge.rc with unique service name
```

### Implementing Event Subscriptions

For high-frequency data (speed, RPM), use vSOME/IP events:

```cpp
// Service side
app_->offer_event(SERVICE_ID, INSTANCE_ID, EVENT_ID, ...);
app_->notify(SERVICE_ID, INSTANCE_ID, EVENT_ID, payload);

// Client side
app_->subscribe(SERVICE_ID, INSTANCE_ID, EVENT_GROUP_ID);
app_->register_message_handler(SERVICE_ID, INSTANCE_ID, EVENT_ID, handler);
```

## Dependencies

**vSOME/IP Libraries** (Location: `external/sdv/vsomeip/` in AOSP 15+)

- `libvsomeip3` - Core library
- `libvsomeip3-cfg` - Configuration support
- `libvsomeip3-sd` - Service discovery
- `libvsomeip3-e2e` - End-to-end protection

**Android Libraries**

- `liblog` - Logging
- `libbase` - Base utilities
- `libutils` - Common utilities

**Requirements**

- Android 15 (AOSP 15) or later
- Standard Android Build System (Soong/Blueprint)
- AOSP-compatible Vehicle HAL

## Resources

- **vSOME/IP GitHub:** https://github.com/COVESA/vsomeip
- **vSOME/IP Documentation:** https://github.com/COVESA/vsomeip/wiki
- **SOME/IP Specification:** Available from AUTOSAR
- **AOSP Vehicle HAL:** https://source.android.com/devices/automotive/vhal
- **COVESA:** https://www.covesa.global/

## License

This project is licensed under the Apache License 2.0. See the [LICENSE](LICENSE) file for details.

```
Copyright (C) 2024 The Android Open Source Project

Licensed under the Apache License, Version 2.0 (the "License");
you may not use this file except in compliance with the License.
You may obtain a copy of the License at

    http://www.apache.org/licenses/LICENSE-2.0

Unless required by applicable law or agreed to in writing, software
distributed under the License is distributed on an "AS IS" BASIS,
WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
See the License for the specific language governing permissions and
limitations under the License.
```

## Acknowledgments

- COVESA for the open-source vSOME/IP implementation
- Android Open Source Project for the Vehicle HAL framework
- The automotive software development community

---

**Note:** This is a reference implementation for educational and development purposes. Production deployments should include additional security, error handling, and safety features appropriate for automotive systems.
