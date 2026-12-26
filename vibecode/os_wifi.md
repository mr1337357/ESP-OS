# Memory Vulnerability Scan Report - os_wifi.c

## Summary
Memory-related vulnerabilities were detected in the provided source code.

---

## 1. Buffer Overflow in `os_wifi_init_sta()` - SSID Parameter

### Location
File: `main/src/os_wifi.c`
Line(s): ~230 (strcpy for ssid)

### Type
Stack-based Buffer Overflow

### Description
The function uses `strcpy()` to copy the SSID into a static buffer without checking the length of the input string. The ESP-IDF `wifi_config_t` structure has fixed-size buffers for SSID and password fields. If a malicious or oversized SSID is provided, it can overflow the destination buffer.

```c
strcpy((char *)wifi_config.sta.ssid, ssid);
```

### Impact
- **Crash**: Process/ESP32 crash due to stack corruption
- **Remote Code Execution**: An attacker could potentially overwrite adjacent memory with shellcode on ESP32
- **Denial of Service**: System instability requiring reboot

### Remediation
Replace `strcpy()` with `strncpy()` or use `strlen()` checks:

```c
uint8_t ssid_max_len = sizeof(wifi_config.sta.ssid) - 1; // Ensure null-terminator space
if (strlen(ssid) < ssid_max_len) {
    strncpy((char *)wifi_config.sta.ssid, ssid, ssid_max_len);
} else {
    // Clamp or reject oversized input
    strncpy((char *)wifi_config.sta.ssid, ssid, ssid_max_len - 1);
    wifi_config.sta.ssid[ssid_max_len - 1] = '\0';
}
```

---

## 2. Buffer Overflow in `os_wifi_init_sta()` - Password Parameter

### Location
File: `main/src/os_wifi.c`
Line(s): ~235 (strcpy for password)

### Type
Stack-based Buffer Overflow

### Description
Similar to the SSID issue, the function uses `strcpy()` without bounds checking for the password parameter. The `wifi_config.sta.password` field has a fixed maximum length (typically 32-64 bytes in ESP-IDF). An oversized password can overflow this buffer.

```c
strcpy((char *)wifi_config.sta.password, pass);
```

### Impact
- **Crash**: Process/ESP32 crash due to stack corruption
- **Remote Code Execution**: Potential to overwrite adjacent memory with malicious code
- **Denial of Service**: System instability requiring reboot

### Remediation
Replace `strcpy()` with bounded copy:

```c
uint8_t password_max_len = sizeof(wifi_config.sta.password) - 1;
if (strlen(pass) < password_max_len) {
    strncpy((char *)wifi_config.sta.password, pass, password_max_len);
} else {
    // Clamp or reject oversized input
    strncpy((char *)wifi_config.sta.password, pass, password_max_len - 1);
    wifi_config.sta.password[password_max_len - 1] = '\0';
}
```

---

## 3. Memory Leak in `os_wifi_init()` / Global Event Group

### Location
File: `main/src/os_wifi.c`
Line(s): ~64-95 (EventGroupHandle creation)

### Type
Memory Leak

### Description
In `os_wifi_init()`, an `EventGroupHandle_t s_wifi_event_group` is created using `xEventGroupCreate()`. However, in normal shutdown or error scenarios where `os_wifi_stop()` is called, this EventGroup handle might not be explicitly freed. While ESP-IDF typically cleans up at system level, improper cleanup paths could lead to memory leaks in long-running applications that frequently init/stop WiFi.

```c
s_wifi_event_group = xEventGroupCreate();
// ... error handling doesn't free s_wifi_event_group ...
wifi_init = 1; // Never sets to NULL again for reset scenarios
```

### Impact
- **Memory Exhaustion**: In systems with frequent WiFi restart cycles, heap/memory could be gradually consumed
- **Resource Starvation**: Eventually could cause OOM (out of memory) conditions

### Remediation
Ensure EventGroup is properly freed in cleanup code:

```c
// Add to os_wifi_stop() or error paths:
if (s_wifi_event_group != NULL) {
    vEventGroupDelete(s_wifi_event_group);
    s_wifi_event_group = NULL;
}
wifi_init = 0; // Allow re-initialization if needed
```

---

## 4. Potential Null Pointer Dereference in `os_wifi_get_status()`

### Location
File: `main/src/os_wifi.c`
Line(s): ~118-127

### Type
Null Pointer Dereference (Conditional)

### Description
While the function checks `if(ip != 0)` before dereferencing, the null check for `my_ip` assignment is conditional on `wifi_mode != WIFI_MODE_NULL`. However, if there's an edge case where WiFi is not properly initialized but the function is called with a valid pointer, and later cleanup happens without proper re-checking, undefined behavior could occur. This is a conditional bug that depends on initialization order.

```c
if(wifi_mode != WIFI_MODE_NULL)
{
    if(ip != 0)
    {
        *ip = my_ip;  // Assumes wifi_mode is set and my_ip is valid
    }
}
```

### Impact
- **Crash**: If called with improper state, could read uninitialized or invalid memory
- **Information Leak**: Could potentially leak internal WiFi state data

### Remediation
Add stricter validation:

```c
int os_wifi_get_status(uint32_t *ip)
{
    // Validate pointer argument first
    if (ip == NULL)
    {
        return -1;  // or appropriate error code
    }
    
    // Ensure WiFi is initialized and connected
    if (wifi_mode != WIFI_MODE_NULL && my_ip != 0)
    {
        *ip = my_ip;
    }
    
    return wifi_mode;
}
```

---

## Additional Observations

### Static Variables Not Cleared
- `static uint32_t my_ip = 0` - Properly initialized, but consider making non-static for better state tracking if needed across modules
- Global static variables (`wifi_init`, `wifi_mode`, etc.) are module-scoped which is good practice for preventing name collisions

### Event Handler Safety
The `event_handler()` function processes events asynchronously. Ensure all handlers don't access local stack memory after returning, as the event loop might continue processing while the calling context unwinds.

---

## Conclusion

Four potential memory-related vulnerabilities were identified:
1. **Buffer Overflow** in os_wifi_init_sta() - SSID parameter (Critical)
2. **Buffer Overflow** in os_wifi_init_sta() - Password parameter (Critical)
3. **Memory Leak** in EventGroup handling (Medium)
4. **Potential Null Pointer Dereference** in os_wifi_get_status() (Low)

Apply the remediations above to harden the code against memory-based attacks and improve reliability.