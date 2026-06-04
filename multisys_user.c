/*
* Developer:           Brady Mills
* Project:             Multithreaded Syscall Simulation (Multi-Client Syscall Simulator via Threads) - User Mode
* Last Updated Date:   4/13/25
* Description:
*       This part of the program is the User Process (Client).
*           1. Connects to server via named pipes
*           2. Provides menu interface for syscall operations
*           3. Handles two-phase operation (manager and client pipes)
*           4. Implements all required client functionality
*/


#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tchar.h>

// Constants
#define MANAGER_PIPE_NAME _T("\\\\.\\pipe\\manager_pipe")            // Name of server's manager pipe
#define BUFFER_SIZE 1024                                             // Max message size for pipe communications

/* Connects to a named pipe with retry logic */
static HANDLE connect_to_pipe(LPCTSTR pipeName, int maxRetries) {
    HANDLE hPipe = INVALID_HANDLE_VALUE;
    int retries = 0;

    // Attempt connection with retries
    while (retries < maxRetries) {
        // Try to open the named pipe
        hPipe = CreateFile(
            pipeName,                     // Pipe name
            GENERIC_READ | GENERIC_WRITE, // Read/write access
            0,                            // No sharing
            NULL,                         // Default security
            OPEN_EXISTING,                // Opens existing pipe
            FILE_FLAG_OVERLAPPED,         // Overlapped mode for async ops (though we use sync here)
            NULL);                        // No template file

        if (hPipe != INVALID_HANDLE_VALUE) {
            // Set pipe to message mode (as opposed to byte mode)
            DWORD mode = PIPE_READMODE_MESSAGE;
            if (SetNamedPipeHandleState(hPipe, &mode, NULL, NULL)) {
                return hPipe;  // Successfully connected and configured
            }
            CloseHandle(hPipe);  // Failed to set mode - close and retry
        }

        DWORD err = GetLastError();
        if (err == ERROR_PIPE_BUSY) {
            // Server is busy - wait and retry
            if (!WaitNamedPipe(pipeName, 3000)) {  // Wait up to 3 seconds
                _tprintf(_T("Timeout waiting for pipe\n"));
                break;
            }
        }
        else {
            _tprintf(_T("Pipe connection error: %d\n"), err);
        }
        retries++;
        Sleep(500);  // Wait before retrying (increasing delay could be better)
    }
    return hPipe;  // Returns INVALID_HANDLE_VALUE if all retries fail
}

/* Performs a complete pipe operation (send request + receive response) */
static BOOL pipe_operation(HANDLE hPipe, int functionCode, const TCHAR* param, TCHAR* response) {
    TCHAR buffer[BUFFER_SIZE] = { 0 };

    // Format message as "functionCode param"
    _stprintf_s(buffer, BUFFER_SIZE, _T("%d %s"), functionCode, param);

    // Send request to server
    DWORD dwWritten;
    if (!WriteFile(hPipe, buffer, (DWORD)(_tcslen(buffer) + 1) * sizeof(TCHAR), &dwWritten, NULL)) {
        DWORD err = GetLastError();
        _tprintf(_T("Failed to send request. Error: %d\n"), err);
        return FALSE;
    }

    // Get response from server
    DWORD dwRead;
    if (!ReadFile(hPipe, response, BUFFER_SIZE * sizeof(TCHAR), &dwRead, NULL)) {
        DWORD err = GetLastError();
        _tprintf(_T("Failed to get response. Error: %d\n"), err);
        return FALSE;
    }

    // Null-terminate the response string
    response[dwRead / sizeof(TCHAR)] = _T('\0');
    return TRUE;
}

/* Main client entry point */
int _tmain() {
    // Main client loop
    while (1) {
        // Phase 1: Manager Pipe Operations
        _tprintf(_T("\n=== Main Menu ===\n"));
        _tprintf(_T("10. Request User Access\n"));  // Get a client pipe
        _tprintf(_T("99. Request Server Exit\n"));  // Shutdown server
        _tprintf(_T("Enter choice: "));

        // Get user input
        int choice;
        _tscanf_s(_T("%d"), &choice);
        while (_gettchar() != _T('\n'));  // Clear input buffer

        // Validate input
        if (choice != 10 && choice != 99) {
            _tprintf(_T("Invalid choice. Please enter 10 or 99.\n"));
            continue;
        }

        // Connect to manager pipe
        HANDLE hManagerPipe = connect_to_pipe(MANAGER_PIPE_NAME, 3);  // 3 retries
        if (hManagerPipe == INVALID_HANDLE_VALUE) {
            _tprintf(_T("Failed to connect to manager pipe\n"));
            continue;
        }

        // Send request to manager pipe
        TCHAR response[BUFFER_SIZE] = { 0 };
        if (!pipe_operation(hManagerPipe, choice, _T(""), response)) {
            CloseHandle(hManagerPipe);
            continue;
        }
        _tprintf(_T("Response: %s\n"), response);

        if (choice == 10) {
            // Phase 2: Client-specific Pipe Operations
            TCHAR clientPipeName[100];
            _tcscpy_s(clientPipeName, _countof(clientPipeName), response);

            // Connect to client-specific pipe
            HANDLE hClientPipe = connect_to_pipe(clientPipeName, 5);  // More retries for client pipe
            if (hClientPipe == INVALID_HANDLE_VALUE) {
                _tprintf(_T("Failed to connect to client pipe\n"));
                CloseHandle(hManagerPipe);
                continue;
            }

            // Set pipe to message mode
            DWORD mode = PIPE_READMODE_MESSAGE;
            if (!SetNamedPipeHandleState(hClientPipe, &mode, NULL, NULL)) {
                _tprintf(_T("Failed to set client pipe state\n"));
                CloseHandle(hClientPipe);
                CloseHandle(hManagerPipe);
                continue;
            }

            // Client operations loop
            BOOL pipeActive = TRUE;
            while (pipeActive) {
                _tprintf(_T("\n=== Client Menu ===\n"));
                _tprintf(_T("0. Exit Thread\n"));               // Return to manager menu
                _tprintf(_T("1. Get System Time\n"));           // Get current time
                _tprintf(_T("2. Get Random Number\n"));         // Get random number
                _tprintf(_T("3. Square a Number\n"));           // Square input number
                _tprintf(_T("4. Convert String to Uppercase\n")); // Convert string
                _tprintf(_T("5. Get My Thread Info\n"));        // Get thread info
                _tprintf(_T("6. Get My Thread Data\n"));        // Get thread data
                _tprintf(_T("7. Set My Thread Data\n"));        // Set thread data
                _tprintf(_T("Enter function code: "));

                // Get function selection
                int functionCode;
                _tscanf_s(_T("%d"), &functionCode);
                while (_gettchar() != _T('\n'));  // Clear input buffer

                // Get parameter for functions that need it
                TCHAR param[BUFFER_SIZE] = { 0 };
                if (functionCode == 3 || functionCode == 4 || functionCode == 7) {
                    _tprintf(_T("Enter parameter: "));
                    _tscanf_s(_T(" %[^\n]"), param, (unsigned)_countof(param));
                    param[_countof(param) - 1] = _T('\0');  // Ensure null-terminated

                    // Validate string length for uppercase conversion
                    if (functionCode == 4 && _tcslen(param) >= BUFFER_SIZE - 10) {
                        _tprintf(_T("Error: Input string too long\n"));
                        continue;
                    }
                }

                // Send request and get response
                if (!pipe_operation(hClientPipe, functionCode, param, response)) {
                    pipeActive = FALSE;  // Connection failed
                    continue;
                }
                _tprintf(_T("Result: %s\n"), response);

                // Exit if client chose to return to manager menu
                if (functionCode == 0) {
                    pipeActive = FALSE;
                }
            }
            CloseHandle(hClientPipe);
        }
        else if (choice == 99) {
            // Server exit requested - close connection and exit
            CloseHandle(hManagerPipe);
            break;
        }
        CloseHandle(hManagerPipe);
    }
    _tprintf(_T("Client exiting.\n"));
    return 0;
}