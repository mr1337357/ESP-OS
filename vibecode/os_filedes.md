# Memory Bug Scan Report: os_filedes.c

## Summary
- **File Analyzed**: `main/src/os_filedes.c`
- **Total Vulnerabilities Found**: 3
- **Severity Levels**: 2 Critical, 1 High

---

## Vulnerability 1: Stack Buffer Overflow (os_file_rel2abs)

### Location
- **File**: `os_filedes.c`
- **Lines**: 156-164

### Type
Stack-based Buffer Overflow

### Description
The function `os_file_rel2abs()` does not perform any bounds checking when constructing the `temp_path` buffer. The code uses `strcpy()` and `strcat()` without verifying that the combined path fits within the 1024-byte `temp_path` buffer:

```c
char temp_path[1024];
temp_path[0] = 0;
temp_path[1023] = 0;
...
strcpy(temp_path, base);      // No length check
strcat(temp_path, "/");       // Could overflow if base is near limit
strcat(temp_path, filename);  // No bounds checking at all
```

This creates multiple attack vectors:
1. If `base` or `filename` exceed available space in `temp_path`, an overflow occurs
2. The manual null terminators at positions 0 and 1023 are insufficient - they don't prevent writes from overrunning the buffer

### Impact
- **Crash**: Application termination due to stack corruption
- **Remote Code Execution**: Stack smashing could allow code execution
- **Information Leak**: Memory beyond `temp_path` may be exposed

### Remediation
```c
char *os_file_rel2abs(const char *base, char *filename)
{
    if (!base || !filename) {
        return NULL;
    }
    
    char temp_path[1024] = {0};
    char combined_path[1024];
    char combined_path_buf[1024];
    
    // Combine base and filename safely with length checks
    int base_len = strlen(base);
    int filename_len = strlen(filename);
    
    if (base_len >= sizeof(temp_path) || 
        filename_len >= sizeof(temp_path) - base_len - 1) {
        return NULL;  // Path too long
    }
    
    strncpy(temp_path, base, sizeof(temp_path) - 2);
    temp_path[sizeof(temp_path) - 1] = '\0';  // Ensure null-termination
    strcat(temp_path, "/");
    strncat(temp_path, filename, sizeof(temp_path) - strlen(temp_path) - 1);
    
    if (realpath(temp_path, combined_path_buf)) {
        return combined_path_buf;
    }
    return NULL;
}
```

---

## Vulnerability 2: Use of Uninitialized Global Variable

### Location
- **File**: `os_filedes.c`
- **Line**: 30

### Type
Uninitialized Memory Access / Heap/Buffer Leak (via realpath)

### Description
The global variable `combined_path[1024]` is declared but never initialized:

```c
static char combined_path[1024];  // Never initialized!
```

This array is used as the output buffer for `realpath()` in multiple calls. While `realpath()` may properly write to this buffer, any code that accesses `combined_path` before `realpath()` has populated it will read uninitialized memory. Additionally, if there are multiple threads calling functions that use `combined_path`, race conditions could occur.

### Impact
- **Undefined Behavior**: Reading uninitialized stack/global memory leads to unpredictable crashes
- **Information Leak**: Memory contents may be exposed
- **Security Bypass**: Attacker-controlled data from previous realpath calls might leak through global state

### Remediation
```c
// Move combined_path declaration inside the function where it's used
// OR initialize it at module load time
static char combined_path[1024] = {0};  // Zero-initialize the buffer

// Better yet, pass output buffer as parameter:
char *os_file_rel2abs(const char *base, char *filename, char *output_buf)
{
    if (!base || !filename || !output_buf) {
        return NULL;
    }
    
    // Construct temp_path and realpath it
    // Write result directly to output_buf
    
    return output_buf;
}
```

---

## Vulnerability 3: Potential Out-of-Bounds Access in os_file_readdir

### Location
- **File**: `os_filedes.c`
- **Line**: 257-260

### Type
Out-of-Bounds Write / Struct Size Mismatch

### Description
The function copies from the result of `readdir()` to a user-provided `struct dirent *dent` without verifying that `dent` can actually hold the data:

```c
d2 = readdir(files[fd].fdir);
if (!d2) {
    return -1;
}
memcpy(dent, d2, sizeof(struct dirent));  // NO SIZE CHECK!
return 0;
```

The problem: `struct dirent` can vary in size across different systems (it often includes padding and variable-length fields). The `sizeof(struct dirent)` might not be sufficient to hold all data that `readdir()` returns. This should instead use the correct field sizes from the original struct or check against a known-safe maximum.

### Impact
- **Buffer Overflow**: If `dent` is smaller than what `readdir()` writes, memory corruption occurs
- **Information Leak**: Data from adjacent stack/heap regions could be exposed

### Remediation
```c
int os_file_readdir(int fd, struct dirent *dent)
{
    struct dirent *d2;
    
    if (fd < 0 || fd >= OS_MAX_FILES) {
        return -1;
    }
    if (files[fd].opencount < 1) {
        return -1;
    }
    if (!(files[fd].flags & OS_FILE_ISDIR)) {
        return -1;
    }
    
    d2 = readdir(files[fd].fdir);
    if (!d2) {
        return -1;
    }
    
    // Check that dent is large enough (handle padding, etc.)
    size_t min_size = sizeof(struct dirent) + 64;  // Add safety margin
    if (!dent || sizeof(*dent) < min_size) {
        return -1;
    }
    
    memcpy(dent, d2, min_size);
    return 0;
}
```

---

## No Vulnerabilities Found:
- No use-after-free patterns detected (opencount protects against accessing closed resources)
- No double-free patterns (opencount properly decrements before resource cleanup)
- No memory leaks from dynamic allocation (no malloc/memalloc usage in this file)

However, note that these functions lack RAII-style cleanup if they fail partway through execution.

---

## Recommendations Summary

1. **Replace all `strcpy()`/`strcat()` with `strncpy()`/`strncat()`** with explicit bounds checks
2. **Always initialize global buffers** at module load time or use local variables
3. **Add input validation for all pointers** passed to functions
4. **Use fixed struct sizes or macro constants** rather than sizeof() of user-supplied pointers
5. **Consider using safer path construction libraries** like GNU libpath or custom helpers

---

*Report generated by Memory Scan Tool based on memory_scan.md specifications*