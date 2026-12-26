# Memory Vulnerability Scan Report for main.c

## Summary
The scan identified **3 memory-related vulnerabilities** requiring immediate attention.

---

## 1. Buffer Overflow - Heap Buffer Overwrite Risk

### Location: `main/src/main.c`, Lines 29-34 (in function `list_dir`)

```c
char *name = malloc(256);
strcpy(name,dirname);
strcat(name,"/");
strcat(name,f->d_name);
```

### Type: Heap Buffer Overflow

### Description:
The `name` buffer is allocated with a fixed size of 256 bytes. However, the code concatenates three strings without bounds checking:
1. `dirname` - could be much longer than expected
2. "/" - path separator
3. `f->d_name` - directory/file name from `readdir()`

The maximum path length in Linux is typically 4096 bytes (PATH_MAX), and filenames can also exceed 256 bytes in edge cases. Using `strcpy` and `strcat` without length limits makes this vulnerable to buffer overflow.

### Impact:
- **Stack-based Buffer Overflow**: If the combined string exceeds 256 bytes, it will overwrite adjacent heap memory
- **Heap Corruption**: Can lead to corruption of heap metadata, potentially causing crashes, data corruption, or arbitrary code execution
- **Denial of Service**: Application crash or unpredictable behavior when processing long paths

### Remediation:
Use `strncpy` and `strncat` with explicit length limits:

```c
char *name = malloc(256);
strncpy(name, dirname, 253);  // Leave room for "/" and null terminator
name[253] = '\0';             // Ensure null termination
strncat(name, "/", 1);        // Append "/" safely
strncat(name, f->d_name, 250);// Append filename with limit
```

Better yet, increase buffer size to match typical path limits:
```c
char *name = malloc(512);     // Safe for most paths on Linux
```

---

## 2. Incorrect File Descriptor Handling (Side Effect Risk)

### Location: `main/src/main.c`, Lines 49-53 (in function `init_launcher`)

```c
fd = os_file_adopt(stdout);
printf("stdout fileno %d\n",fileno(stdin));  // BUG: prints stdin instead of stdout
current->filedes_list[0] = fd;
current->filedes_list[1] = fd;  // Same FD for stdout and stderr!
current->filedes_list[2] = fd;  // Same FD for stdin too!
```

### Type: Logic/Resource Allocation Bug

### Description:
This is not a traditional memory vulnerability, but it's a significant resource handling bug with potential side effects:
1. All three file descriptor slots (stdin, stdout, stderr) are assigned the same file descriptor from `stdout`
2. The printf statement has a typo - it prints `fileno(stdin)` instead of `fileno(stdout)`
3. This can lead to unpredictable I/O behavior where output goes to the wrong stream

### Impact:
- **Information Leak**: May inadvertently print sensitive information to stderr/stdin
- **I/O Confusion**: Output destinations become confused, breaking expected program behavior
- **Debugging Difficulties**: Harder to diagnose issues when stdout/stderr are aliased

### Remediation:
```c
fd = os_file_adopt(stdout);
current->filedes_list[1] = fd;  // Correct assignment for stdout

fd = os_file_adopt(stderr);     // Allocate stderr separately
current->filedes_list[2] = fd;  // Assignment for stderr

// Optionally handle stdin separately if needed:
fd = os_file_adopt(stdin);
current->filedes_list[0] = fd;
```

---

## 3. Potential Use-After-Free in Recursive Context

### Location: `main/src/main.c`, Lines 29-34 (in function `list_dir`)

```c
if(f->d_type == DT_DIR) {
    char *name = malloc(256);
    // ... build path ...
    list_dir(name,indent+2);
    free(name);  // FREE BEFORE RETURN - but called from within recursive context
}
```

### Type: Use-After-Free Risk (Context Dependent)

### Description:
This is a borderline case. The `free(name)` happens after `list_dir()` returns, so technically the memory isn't freed while it's still being used in this scope. However, there's a design smell here:
- Memory allocated for one recursive call path should ideally be handled per-call-stack context
- If `list_dir` fails or returns early for some reason, proper cleanup is needed

**Note**: This is less critical than traditional UAF but represents poor resource management patterns in recursive code.

### Impact:
- **Low**: Direct use-after-free not present (free happens after return)
- **Medium Pattern Risk**: Encourages fragile memory ownership semantics

### Remediation:
While the current pattern works, for cleaner code and better error handling:

```c
if(f->d_type == DT_DIR) {
    char *name = malloc(256);
    if (!name) return;  // Handle allocation failure
    
    strcpy(name, dirname);
    strcat(name, "/");
    strcat(name, f->d_name);
    
    list_dir(name, indent + 2);
}
// Memory is freed at end of scope (after function returns from this call chain)
```

---

## Conclusions

| Vulnerability | Severity | Priority |
|---------------|----------|----------|
| Buffer Overflow in `list_dir` | **HIGH** | Critical |
| File Descriptor Mismanagement | **MEDIUM** | Important |
| Resource Management Pattern | **LOW** | Recommended |

## Recommendations
1. **Critical**: Fix buffer overflow in `list_dir` immediately - this is the highest risk
2. **Important**: Correct file descriptor assignments to avoid I/O confusion
3. **Good Practice**: Consider using static analysis tools (e.g., AddressSanitizer, Coverity) for CI/CD pipeline
