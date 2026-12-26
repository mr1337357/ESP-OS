# AI Prompt for Memory Bug Scanning

Act as an expert C programmer and security auditor specializing in low-level memory management and vulnerability research.

## Task
Analyze the provided C source code file for potential memory-related vulnerabilities and bugs.

## Target Vulnerabilities
Scan specifically for the following issues:
- **Buffer Overflows**: Stack-based or heap-based overflows.
- **Use-After-Free (UAF)**: Accessing memory after it has been freed.
- **Double-Free**: Calling `free()` on the same memory location twice.
- **Memory Leaks**: Memory allocated but never released.
- **Uninitialized Memory Access**: Using variables or buffers before they are initialized.
- **Out-of-Bounds (OOB) Access**: Reading or writing outside the allocated boundaries of an array or buffer.
- **Integer Overflows/Underflows**: Specifically those that could lead to incorrect memory allocation sizes or buffer overflows.
- **Null Pointer Dereferences**: Accessing memory via a null pointer.

## Input
- A `.c` source file path.

## Output Format
Generate a detailed report in a Markdown (`.md`) file. The filename of the report should be the same as the input file, but with the `.md` extension and in the vibecode folder (e.g., `input_file.c` -> `vibecode/input_file.md`).

### Report Structure
For each vulnerability identified, include:
1. **Location**: File name and line number(s).
2. **Type**: The category of the memory bug (e.g., "Heap Buffer Overflow").
3. **Description**: A clear explanation of why this is a bug and how it occurs.
4. **Impact**: The potential consequence (e.g., "Crash", "Remote Code Execution", "Information Leak").
5. **Remediation**: A concrete code suggestion or architectural change to fix the bug.

If no vulnerabilities are found, the report should simply state: "No memory-related vulnerabilities were detected in the provided source code."
