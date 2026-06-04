/*
* Developer:           Brady Mills
* Project:             Multithreaded Syscall Simulation (Multi-Client Syscall Simulator via Threads) - Kernel Mode
* Last Updated Date:   4/13/25
* Description:
*       This part of the program is the Kernel Process (Server).
*           1. Handles multiple client connections via threads
*           2. Processes client requests concurrently
*           3. Manages shared resources with mutexes
*           4. Implements all required syscall functions (1-7)
*/


#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ctype.h>
#include <tchar.h>

// Constants
#define MANAGER_PIPE_NAME _T("\\\\.\\pipe\\manager_pipe")             // Main pipe name for client connections
#define BUFFER_SIZE 1024                                             // Max message size for pipe communications
#define MAX_CLIENTS 3                                               // Maximum concurrent client connections (set to 3 based off announcement on Canvas)

/* Client Data Block structure - stores per-client information */
typedef struct {
    int cdbid;                  // Unique client ID (-1 when slot is available)
    TCHAR pipename[100];        // Client-specific pipe name (format: \\.\pipe\client_<id>)
    int data;                   // Client-specific data storage (can be set/get by client)
    HANDLE hThread;             // Handle to client's worker thread
    HANDLE hPipe;               // Handle to client's communication pipe
    HANDLE hStopEvent;          // Event to signal thread termination (manual-reset event)
    HANDLE hPipeReadyEvent;     // Event to signal pipe creation complete (manual-reset event)
} ClientDataBlock;

// Global variables (static for file scope)
static ClientDataBlock CDB_Table[MAX_CLIENTS];  // Table of active clients
static HANDLE hMutex;                           // Mutex for thread-safe access to shared resources
static int nextClientId = 0;                    // Counter for assigning unique client IDs

/* Forward declarations for thread and handler functions */
static DWORD WINAPI ClientThread(LPVOID lpParam);  // Worker thread function for each client
static void CleanupThreads(void);                  // Cleanup all threads during shutdown
static int process_client_request(int functionCode, TCHAR* param, TCHAR* response, int clientId);  // Request dispatcher

/* Handler function prototypes for each syscall operation */
static void handleExitThread(TCHAR* response, int clientId);          // Function 0
static void handleGetSystemTime(TCHAR* response);                     // Function 1
static void handleGetRandomNumber(TCHAR* response);                   // Function 2
static void handleSquareNumber(TCHAR* param, TCHAR* response);        // Function 3
static void handleConvertToUppercase(TCHAR* param, TCHAR* response);  // Function 4
static void handleGetThreadInfo(TCHAR* response, int clientId);       // Function 5
static void handleGetThreadData(TCHAR* response, int clientId);       // Function 6
static void handleSetThreadData(TCHAR* param, TCHAR* response, int clientId);  // Function 7
static void handleInvalidFunction(TCHAR* response);                   // Invalid function handler

/* Wrapper functions to provide uniform interface for jump table */
// Each wrapper adapts between the standard interface and specific handler requirements

// Wrapper for ExitThread (Function Code 0)
static void wrapper_case0(TCHAR* param, TCHAR* response, int clientId) {
    UNREFERENCED_PARAMETER(param);  // This function doesn't use the param
    handleExitThread(response, clientId);  // Delegate to actual handler
}

// Wrapper for GetSystemTime (Function Code 1)
static void wrapper_case1(TCHAR* param, TCHAR* response, int clientId) {
    UNREFERENCED_PARAMETER(param);      // Doesn't need input parameter
    UNREFERENCED_PARAMETER(clientId);   // Doesn't need client context
    handleGetSystemTime(response);      // Delegate to handler
}

// Wrapper for GetRandomNumber (Function Code 2)
static void wrapper_case2(TCHAR* param, TCHAR* response, int clientId) {
    UNREFERENCED_PARAMETER(param);
    UNREFERENCED_PARAMETER(clientId);
    handleGetRandomNumber(response);
}

// Wrapper for SquareNumber (Function Code 3)
static void wrapper_case3(TCHAR* param, TCHAR* response, int clientId) {
    UNREFERENCED_PARAMETER(clientId);  // Doesn't need client ID
    handleSquareNumber(param, response);  // Needs parameter but not client ID
}

// Wrapper for ConvertToUppercase (Function Code 4)
static void wrapper_case4(TCHAR* param, TCHAR* response, int clientId) {
    UNREFERENCED_PARAMETER(clientId);
    handleConvertToUppercase(param, response);
}

// Wrapper for GetThreadInfo (Function Code 5)
static void wrapper_case5(TCHAR* param, TCHAR* response, int clientId) {
    UNREFERENCED_PARAMETER(param);  // Doesn't need input parameter
    handleGetThreadInfo(response, clientId);  // Needs client ID
}

// Wrapper for GetThreadData (Function Code 6)
static void wrapper_case6(TCHAR* param, TCHAR* response, int clientId) {
    UNREFERENCED_PARAMETER(param);
    handleGetThreadData(response, clientId);
}

// Wrapper for SetThreadData (Function Code 7)
static void wrapper_case7(TCHAR* param, TCHAR* response, int clientId) {
    handleSetThreadData(param, response, clientId);  // Uses all parameters
}

/* Jump table structure for dispatching function calls */
typedef struct {
    int functionCode;                   // Syscall function number (0-7)
    void (*handler)(TCHAR*, TCHAR*, int);  // Pointer to handler function with standard signature
} FunctionHandler;

// Jump table initialization - maps function codes to their wrapper functions
static const FunctionHandler jumpTable[] = {
    {0, wrapper_case0},  // ExitThread
    {1, wrapper_case1},  // GetSystemTime
    {2, wrapper_case2},  // GetRandomNumber
    {3, wrapper_case3},  // SquareNumber
    {4, wrapper_case4},  // ConvertToUppercase
    {5, wrapper_case5},  // GetThreadInfo
    {6, wrapper_case6},  // GetThreadData
    {7, wrapper_case7}   // SetThreadData
};

/* Core request processing function - dispatches to appropriate handler */
static int process_client_request(int functionCode, TCHAR* param, TCHAR* response, int clientId) {
    // Search jump table for matching function code
    for (size_t i = 0; i < sizeof(jumpTable) / sizeof(jumpTable[0]); i++) {
        if (jumpTable[i].functionCode == functionCode) {
            jumpTable[i].handler(param, response, clientId);  // Call the wrapper
            return 0;  // Success
        }
    }
    // No matching function found - handle as invalid
    handleInvalidFunction(response);
    return 0;
}

/* Handler function implementations */

// Handle ExitThread (Function Code 0) - Client requests thread termination
static void handleExitThread(TCHAR* response, int clientId) {
    _stprintf_s(response, BUFFER_SIZE, _T("Thread %d exiting"), clientId);
}

// Handle GetSystemTime (Function Code 1) - Returns current system time
static void handleGetSystemTime(TCHAR* response) {
    SYSTEMTIME st;
    GetLocalTime(&st);  // Get current local time
    _stprintf_s(response, BUFFER_SIZE, _T("%02d:%02d:%02d"), st.wHour, st.wMinute, st.wSecond);
}

// Handle GetRandomNumber (Function Code 2) - Returns random number 0-99
static void handleGetRandomNumber(TCHAR* response) {
    WaitForSingleObject(hMutex, INFINITE);  // Protect shared rand() state
    int randomNum = rand() % 100;           // Generate random number
    ReleaseMutex(hMutex);                   // Release lock
    _stprintf_s(response, BUFFER_SIZE, _T("%d"), randomNum);
}

// Handle SquareNumber (Function Code 3) - Squares the input number with overflow check
static void handleSquareNumber(TCHAR* param, TCHAR* response) {
    if (param == NULL) {
        _stprintf_s(response, BUFFER_SIZE, _T("Error: Null parameter"));
        return;
    }

    long num = 0;
    if (_stscanf_s(param, _T("%ld"), &num) == 1) {
        // Check for potential integer overflow (46340 is sqrt(2^31-1))
        if (num > 46340 || num < -46340) {
            _stprintf_s(response, BUFFER_SIZE, _T("Error: Number too large"));
        }
        else {
            long result = num * num;
            _stprintf_s(response, BUFFER_SIZE, _T("%ld"), result);
        }
    }
    else {
        _stprintf_s(response, BUFFER_SIZE, _T("Error: Invalid number"));
    }
}

// Handle ConvertToUppercase (Function Code 4) - Converts input string to uppercase
static void handleConvertToUppercase(TCHAR* param, TCHAR* response) {
    if (param == NULL) {
        _stprintf_s(response, BUFFER_SIZE, _T("Error: Null parameter"));
        return;
    }

    size_t len = _tcslen(param);
    if (len == 0) {
        _stprintf_s(response, BUFFER_SIZE, _T("Error: Empty string"));
    }
    else if (len >= BUFFER_SIZE) {
        _stprintf_s(response, BUFFER_SIZE, _T("Error: String too long"));
    }
    else {
        // Convert each character to uppercase
        for (size_t i = 0; i < len; i++) {
            response[i] = _totupper(param[i]);
        }
        response[len] = _T('\0');  // Null-terminate the result
    }
}

// Handle GetThreadInfo (Function Code 5) - Returns client's thread information
static void handleGetThreadInfo(TCHAR* response, int clientId) {
    int foundIndex = -1;
    WaitForSingleObject(hMutex, INFINITE);  // Lock CDB table

    // Search for client in CDB table
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (CDB_Table[i].cdbid == clientId) {
            foundIndex = i;
            break;
        }
    }

    if (foundIndex != -1) {
        // Format: "Thread X, Pipe: name, Data: Y"
        _stprintf_s(response, BUFFER_SIZE, _T("Thread %d, Pipe: %s, Data: %d"),
            clientId, CDB_Table[foundIndex].pipename, CDB_Table[foundIndex].data);
    }
    else {
        _stprintf_s(response, BUFFER_SIZE, _T("Error: Thread not found"));
    }
    ReleaseMutex(hMutex);  // Unlock CDB table
}

// Handle GetThreadData (Function Code 6) - Returns client's stored data value
static void handleGetThreadData(TCHAR* response, int clientId) {
    int foundIndex = -1;
    WaitForSingleObject(hMutex, INFINITE);
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (CDB_Table[i].cdbid == clientId) {
            foundIndex = i;
            break;
        }
    }
    if (foundIndex != -1) {
        _stprintf_s(response, BUFFER_SIZE, _T("%d"), CDB_Table[foundIndex].data);
    }
    else {
        _stprintf_s(response, BUFFER_SIZE, _T("Error: Thread not found"));
    }
    ReleaseMutex(hMutex);
}

// Handle SetThreadData (Function Code 7) - Sets client's stored data value
static void handleSetThreadData(TCHAR* param, TCHAR* response, int clientId) {
    if (param == NULL) {
        _stprintf_s(response, BUFFER_SIZE, _T("Error: Null parameter"));
        return;
    }

    long newData = 0;
    if (_stscanf_s(param, _T("%ld"), &newData) == 1) {
        WaitForSingleObject(hMutex, INFINITE);
        // Find and update client's data
        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (CDB_Table[i].cdbid == clientId) {
                CDB_Table[i].data = (int)newData;
                break;
            }
        }
        ReleaseMutex(hMutex);
        _stprintf_s(response, BUFFER_SIZE, _T("Data set to %ld"), newData);
    }
    else {
        _stprintf_s(response, BUFFER_SIZE, _T("Error: Invalid number"));
    }
}

// Handle invalid function codes
static void handleInvalidFunction(TCHAR* response) {
    _stprintf_s(response, BUFFER_SIZE, _T("Error: Invalid function code"));
}

/* Thread cleanup function - called during server shutdown */
static void CleanupThreads(void) {
    WaitForSingleObject(hMutex, INFINITE);  // Lock shared resources

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (CDB_Table[i].hThread != NULL) {
            // Signal thread to exit gracefully
            SetEvent(CDB_Table[i].hStopEvent);

            // Wait for thread to exit (3 second timeout)
            if (WaitForSingleObject(CDB_Table[i].hThread, 3000) == WAIT_TIMEOUT) {
                TerminateThread(CDB_Table[i].hThread, 0);  // Force termination if needed
                _tprintf(_T("[Cleanup] Thread %d forcibly terminated\n"), CDB_Table[i].cdbid);
            }

            // Clean up resources
            if (CDB_Table[i].hPipe != INVALID_HANDLE_VALUE) {
                DisconnectNamedPipe(CDB_Table[i].hPipe);
                CloseHandle(CDB_Table[i].hPipe);
            }
            CloseHandle(CDB_Table[i].hThread);
            CloseHandle(CDB_Table[i].hStopEvent);
            CloseHandle(CDB_Table[i].hPipeReadyEvent);
            CDB_Table[i].cdbid = -1;  // Mark slot as available
        }
    }
    nextClientId = 0;  // Reset ID counter
    ReleaseMutex(hMutex);
}

/* Client thread function - handles all communication for one client */
static DWORD WINAPI ClientThread(LPVOID lpParam) {
    int index = *(int*)lpParam;  // Get our CDB table index
    free(lpParam);  // Free the allocated index memory

    ClientDataBlock* cdb = &CDB_Table[index];
    int clientId = cdb->cdbid;
    _tprintf(_T("[Thread %d] Starting for pipe: %s\n"), clientId, cdb->pipename);

    // Create the client-specific named pipe
    cdb->hPipe = CreateNamedPipe(
        cdb->pipename,                          // Pipe name
        PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED,  // Read/write access
        PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT,  // Message mode, blocking
        1,                                      // Single instance
        BUFFER_SIZE * sizeof(TCHAR),            // Output buffer size
        BUFFER_SIZE * sizeof(TCHAR),            // Input buffer size
        30000,                                  // Client timeout (ms)
        NULL);                                  // Security attributes

    if (cdb->hPipe == INVALID_HANDLE_VALUE) {
        DWORD err = GetLastError();
        _tprintf(_T("[Thread %d] Failed to create pipe. Error: %d\n"), clientId, err);
        return 0;
    }

    // Signal that pipe is ready for client connection
    SetEvent(cdb->hPipeReadyEvent);

    // Prepare handles to wait on (stop event and pipe)
    HANDLE waitHandles[2] = { cdb->hStopEvent, NULL };
    DWORD waitResult;

    // Main client service loop
    while (1) {
        // Wait for client connection
        BOOL connected = ConnectNamedPipe(cdb->hPipe, NULL) ? TRUE :
            (GetLastError() == ERROR_PIPE_CONNECTED);

        if (connected) {
            _tprintf(_T("[Thread %d] Client connected\n"), clientId);
            waitHandles[1] = cdb->hPipe;  // Add pipe to wait handles

            // Communication loop
            while (1) {
                TCHAR buffer[BUFFER_SIZE] = { 0 };
                DWORD dwRead;

                // Wait for either stop signal or pipe activity
                waitResult = WaitForMultipleObjects(2, waitHandles, FALSE, INFINITE);
                if (waitResult == WAIT_OBJECT_0) {  // Stop event signaled
                    break;
                }

                // Read client request
                if (ReadFile(cdb->hPipe, buffer, (BUFFER_SIZE - 1) * sizeof(TCHAR), &dwRead, NULL)) {
                    buffer[dwRead / sizeof(TCHAR)] = _T('\0');  // Null-terminate

                    // Parse function code and parameter
                    int functionCode = -1;
                    TCHAR param[BUFFER_SIZE] = { 0 };
                    _stscanf_s(buffer, _T("%d %[^\n]"), &functionCode, param, (unsigned)_countof(param));

                    // Process request and prepare response
                    TCHAR response[BUFFER_SIZE] = { 0 };
                    process_client_request(functionCode, param, response, clientId);

                    // Ensure response doesn't overflow buffer
                    DWORD responseLength = (DWORD)(_tcslen(response) + 1) * sizeof(TCHAR);
                    if (responseLength > BUFFER_SIZE * sizeof(TCHAR)) {
                        responseLength = (BUFFER_SIZE - 1) * sizeof(TCHAR);
                        response[responseLength / sizeof(TCHAR)] = _T('\0');
                    }

                    // Send response
                    DWORD dwWritten;
                    if (!WriteFile(cdb->hPipe, response, responseLength, &dwWritten, NULL)) {
                        _tprintf(_T("[Thread %d] Failed to write response. Error: %d\n"), clientId, GetLastError());
                        break;
                    }

                    // Exit if client requested thread termination
                    if (functionCode == 0) {
                        break;
                    }
                }
                else {
                    DWORD err = GetLastError();
                    if (err == ERROR_BROKEN_PIPE) {
                        _tprintf(_T("[Thread %d] Client disconnected\n"), clientId);
                    }
                    else {
                        _tprintf(_T("[Thread %d] Read error: %d\n"), clientId, err);
                    }
                    break;
                }
            }
        }

        // Disconnect and prepare for next client
        DisconnectNamedPipe(cdb->hPipe);
        if (WaitForSingleObject(cdb->hStopEvent, 0) == WAIT_OBJECT_0) {
            break;  // Exit if stop event signaled
        }
    }

    // Clean up and mark this slot as available
    WaitForSingleObject(hMutex, INFINITE);
    cdb->cdbid = -1;
    ReleaseMutex(hMutex);
    ExitThread(0);
    return 0;
}

/* Main server entry point */
int _tmain() {
    // Initialize random number generator
    srand((unsigned int)time(NULL));

    // Initialize client table
    for (int i = 0; i < MAX_CLIENTS; i++) {
        CDB_Table[i].cdbid = -1;  // Mark as available
        CDB_Table[i].pipename[0] = _T('\0');
        CDB_Table[i].data = rand() % 1001;  // Initialize with random data
        CDB_Table[i].hThread = NULL;
        CDB_Table[i].hPipe = INVALID_HANDLE_VALUE;

        // Create synchronization events
        CDB_Table[i].hStopEvent = CreateEvent(NULL, TRUE, FALSE, NULL);
        CDB_Table[i].hPipeReadyEvent = CreateEvent(NULL, TRUE, FALSE, NULL);

        if (CDB_Table[i].hStopEvent == NULL || CDB_Table[i].hPipeReadyEvent == NULL) {
            _tprintf(_T("Failed to create events for client %d\n"), i);
            return 1;
        }
    }

    // Create mutex for thread synchronization
    hMutex = CreateMutex(NULL, FALSE, NULL);
    if (hMutex == NULL) {
        _tprintf(_T("Failed to create mutex. Error: %d\n"), GetLastError());
        return 1;
    }

    // Create the manager named pipe
    HANDLE hManagerPipe = CreateNamedPipe(
        MANAGER_PIPE_NAME,
        PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED,
        PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT,
        MAX_CLIENTS,  // Maximum instances
        BUFFER_SIZE * sizeof(TCHAR),
        BUFFER_SIZE * sizeof(TCHAR),
        0,  // Default timeout
        NULL);

    if (hManagerPipe == INVALID_HANDLE_VALUE) {
        _tprintf(_T("Failed to create manager pipe. Error: %d\n"), GetLastError());
        CloseHandle(hMutex);
        return 1;
    }

    _tprintf(_T("[Kernel] Server started and waiting for connections...\n"));

    // Main server loop
    while (1) {
        // Wait for client connection to manager pipe
        if (ConnectNamedPipe(hManagerPipe, NULL) || GetLastError() == ERROR_PIPE_CONNECTED) {
            TCHAR buffer[BUFFER_SIZE] = { 0 };
            DWORD dwRead;

            // Read client request
            if (ReadFile(hManagerPipe, buffer, (BUFFER_SIZE - 1) * sizeof(TCHAR), &dwRead, NULL)) {
                buffer[dwRead / sizeof(TCHAR)] = _T('\0');

                // Parse function code and parameter
                int functionCode = -1;
                TCHAR param[BUFFER_SIZE] = { 0 };
                _stscanf_s(buffer, _T("%d %[^\n]"), &functionCode, param, (unsigned)_countof(param));

                TCHAR response[BUFFER_SIZE] = { 0 };
                DWORD dwWritten;

                // Handle manager functions (10 and 99)
                if (functionCode == 10) {  // Request User Access
                    WaitForSingleObject(hMutex, INFINITE);

                    // Find available client slot
                    int freeIndex = -1;
                    for (int i = 0; i < MAX_CLIENTS; i++) {
                        if (CDB_Table[i].cdbid == -1) {
                            freeIndex = i;
                            break;
                        }
                    }

                    if (freeIndex == -1) {
                        _stprintf_s(response, BUFFER_SIZE, _T("Error: Server is full"));
                    }
                    else {
                        // Assign new client ID and pipe name
                        CDB_Table[freeIndex].cdbid = nextClientId++;
                        _stprintf_s(CDB_Table[freeIndex].pipename, _countof(CDB_Table[freeIndex].pipename),
                            _T("\\\\.\\pipe\\client_%d"), CDB_Table[freeIndex].cdbid);

                        // Allocate memory for thread parameter
                        int* pIndex = (int*)malloc(sizeof(int));
                        if (pIndex == NULL) {
                            _stprintf_s(response, BUFFER_SIZE, _T("Error: Memory allocation failed"));
                            CDB_Table[freeIndex].cdbid = -1;
                            nextClientId--;
                        }
                        else {
                            *pIndex = freeIndex;
                            ResetEvent(CDB_Table[freeIndex].hStopEvent);
                            ResetEvent(CDB_Table[freeIndex].hPipeReadyEvent);

                            // Create worker thread for this client
                            CDB_Table[freeIndex].hThread = CreateThread(NULL, 0, ClientThread, pIndex, 0, NULL);
                            if (CDB_Table[freeIndex].hThread == NULL) {
                                _stprintf_s(response, BUFFER_SIZE, _T("Error: Thread creation failed"));
                                free(pIndex);
                                CDB_Table[freeIndex].cdbid = -1;
                                nextClientId--;
                            }
                            else {
                                // Wait for thread to create its pipe before returning name
                                WaitForSingleObject(CDB_Table[freeIndex].hPipeReadyEvent, INFINITE);
                                _stprintf_s(response, BUFFER_SIZE, _T("%s"), CDB_Table[freeIndex].pipename);
                            }
                        }
                    }
                    ReleaseMutex(hMutex);
                }
                else if (functionCode == 99) {  // Request Server Exit
                    _stprintf_s(response, BUFFER_SIZE, _T("Server shutting down"));
                    DWORD responseLength = (DWORD)(_tcslen(response) + 1) * sizeof(TCHAR);
                    WriteFile(hManagerPipe, response, responseLength, &dwWritten, NULL);

                    // Clean up all resources
                    CleanupThreads();
                    CloseHandle(hManagerPipe);
                    CloseHandle(hMutex);
                    return 0;
                }
                else {
                    _stprintf_s(response, BUFFER_SIZE, _T("Error: Invalid manager function"));
                }

                // Send response to client
                DWORD responseLength = (DWORD)(_tcslen(response) + 1) * sizeof(TCHAR);
                if (responseLength > BUFFER_SIZE * sizeof(TCHAR)) {
                    responseLength = (BUFFER_SIZE - 1) * sizeof(TCHAR);
                    response[responseLength / sizeof(TCHAR)] = _T('\0');
                }
                WriteFile(hManagerPipe, response, responseLength, &dwWritten, NULL);
            }
            // Disconnect from client
            DisconnectNamedPipe(hManagerPipe);
        }
    }
    return 0;
}