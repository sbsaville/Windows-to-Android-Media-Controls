#include <winsock2.h>
#include <ws2bth.h>
#include <windows.h>
#include <vector>
#include <string>
#include <BluetoothAPIs.h>
#include "resource.h"

// Global Variables
SOCKET g_listenSocket = INVALID_SOCKET;
SOCKET g_clientSocket = INVALID_SOCKET;
bool g_bRunning = true;

// Forward declarations
LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
void CreateTrayIcon(HWND hwnd);
void ShowContextMenu(HWND hwnd);
DWORD WINAPI HidListenThread(LPVOID lpParam);
void SendPlayPause(SOCKET s);

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow)
{
    // Register the window class.
    const wchar_t CLASS_NAME[] = L"Bluetooth Keyboard Emulator";

    WNDCLASS wc = { };

    wc.lpfnWndProc = WindowProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;

    RegisterClass(&wc);

    // Create the window.
    HWND hwnd = CreateWindowEx(
        0,                              // Optional window styles.
        CLASS_NAME,                     // Window class
        L"Bluetooth Keyboard Emulator", // Window text
        WS_OVERLAPPEDWINDOW,            // Window style

        // Size and position
        CW_USEDEFAULT, CW_USEDEFAULT, 200, 120,

        NULL,       // Parent window
        NULL,       // Menu
        hInstance,  // Instance handle
        NULL        // Additional application data
    );

    if (hwnd == NULL)
    {
        return 0;
    }

    CreateTrayIcon(hwnd);
    CreateThread(NULL, 0, HidListenThread, NULL, 0, NULL);

    // Run the message loop.
    MSG msg = { };
    while (GetMessage(&msg, NULL, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    return 0;
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_CREATE:
    {
        CreateWindow(
            L"BUTTON",  // Predefined class; Unicode assumed
            L"Play/Pause",      // Button text
            WS_TABSTOP | WS_VISIBLE | WS_CHILD | BS_DEFPUSHBUTTON,  // Styles
            10,         // x position
            10,         // y position
            150,        // Button width
            30,        // Button height
            hwnd,     // Parent window
            (HMENU)IDC_PLAYPAUSE_BUTTON,
            (HINSTANCE)GetWindowLongPtr(hwnd, GWLP_HINSTANCE),
            NULL);      // Pointer not needed.
    }
    break;
    case WM_COMMAND:
    {
        int wmId = LOWORD(wParam);
        if (wmId == IDC_PLAYPAUSE_BUTTON)
        {
            SendPlayPause(g_clientSocket);
        }
        else if (wmId == 1) // Exit
        {
            DestroyWindow(hwnd);
        }
    }
    break;
    case WM_DESTROY:
    {
        g_bRunning = false;
        if (g_listenSocket != INVALID_SOCKET)
        {
            closesocket(g_listenSocket);
            g_listenSocket = INVALID_SOCKET;
        }
        if (g_clientSocket != INVALID_SOCKET)
        {
            closesocket(g_clientSocket);
            g_clientSocket = INVALID_SOCKET;
        }
        WSACleanup();
        NOTIFYICONDATA nid = { };
        nid.cbSize = sizeof(NOTIFYICONDATA);
        nid.hWnd = hwnd;
        nid.uID = ID_TRAYICON;
        Shell_NotifyIcon(NIM_DELETE, &nid);
        PostQuitMessage(0);
        return 0;
    }
    case WM_TRAYICON:
        if (lParam == WM_LBUTTONDOWN)
        {
            // Show main window
            ShowWindow(hwnd, SW_SHOWNORMAL);
            UpdateWindow(hwnd);
        }
        else if (lParam == WM_RBUTTONDOWN)
        {
            ShowContextMenu(hwnd);
        }
        return 0;
    }
    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}

void CreateTrayIcon(HWND hwnd)
{
    NOTIFYICONDATA nid = { };
    nid.cbSize = sizeof(NOTIFYICONDATA);
    nid.hWnd = hwnd;
    nid.uID = ID_TRAYICON;
    nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid.uCallbackMessage = WM_TRAYICON;
    nid.hIcon = LoadIcon(NULL, IDI_APPLICATION); // Use a standard system icon
    wcscpy_s(nid.szTip, L"Bluetooth Keyboard Emulator");
    Shell_NotifyIcon(NIM_ADD, &nid);
}

void ShowContextMenu(HWND hwnd)
{
    HMENU hMenu = CreatePopupMenu();
    InsertMenu(hMenu, -1, MF_BYPOSITION | MF_STRING, 1, L"E&xit");
    SetForegroundWindow(hwnd);
    TrackPopupMenu(hMenu, TPM_BOTTOMALIGN | TPM_LEFTALIGN, 0, 0, 0, hwnd, NULL);
    DestroyMenu(hMenu);
}

const BYTE g_hidReportDescriptor[] = {
    0x05, 0x0C,        // Usage Page (Consumer)
    0x09, 0x01,        // Usage (Consumer Control)
    0xA1, 0x01,        // Collection (Application)
    0x15, 0x00,        //   Logical Minimum (0)
    0x25, 0x01,        //   Logical Maximum (1)
    0x75, 0x01,        //   Report Size (1)
    0x95, 0x01,        //   Report Count (1)
    0x09, 0xCD,        //   Usage (Play/Pause)
    0x81, 0x02,        //   Input (Data,Var,Abs)
    0x75, 0x07,        //   Report Size (7)
    0x95, 0x01,        //   Report Count (1)
    0x81, 0x03,        //   Input (Const,Var,Abs)
    0xC0               // End Collection
};

SOCKET g_clientSocket = INVALID_SOCKET;

DWORD WINAPI HidListenThread(LPVOID lpParam)
{
    WSADATA wsaData;
    int result = WSAStartup(MAKEWORD(2, 2), &wsaData);
    if (result != 0) {
        return 1;
    }

    g_listenSocket = socket(AF_BTH, SOCK_SEQPACKET, BTHPROTO_L2CAP);
    if (g_listenSocket == INVALID_SOCKET) {
        WSACleanup();
        return 1;
    }

    SOCKADDR_BTH sa;
    memset(&sa, 0, sizeof(sa));
    sa.addressFamily = AF_BTH;
    sa.btAddr = 0;
    sa.serviceClassId = { 0 }; // Service class will be set in the SDP record
    sa.port = 0; // Let the system assign a port

    if (bind(g_listenSocket, (SOCKADDR*)&sa, sizeof(sa)) == SOCKET_ERROR) {
        closesocket(g_listenSocket);
        WSACleanup();
        return 1;
    }

    // Get the assigned port
    int sa_len = sizeof(sa);
    getsockname(g_listenSocket, (SOCKADDR*)&sa, &sa_len);

    // Dynamically construct the SDP record.
    const BYTE sdpRecordPrefix[] = {
        0x35, 0x00, // Service Record (size placeholder)
        0x09, 0x00, 0x01, 0x35, 0x03, 0x19, 0x11, 0x24, // ServiceClassIDList (HID)
        0x09, 0x00, 0x04, 0x35, 0x0C, 0x35, 0x03, 0x19, 0x01, 0x00, 0x35, 0x05, 0x19, 0x00, 0x11, 0x24, 0x01, 0x00, // ProtocolDescriptorList (L2CAP, HIDP)
        0x09, 0x00, 0x05, 0x35, 0x03, 0x19, 0x10, 0x02, // BrowseGroupList (PublicBrowseGroup)
        0x09, 0x00, 0x06, 0x35, 0x09, 0x65, 0x6E, 0x09, 0x00, 0x6A, 0x09, 0x01, 0x00, // LanguageBaseAttributeIDList
        0x09, 0x00, 0x09, 0x35, 0x08, 0x35, 0x06, 0x19, 0x11, 0x24, 0x09, 0x01, 0x01, // ProfileDescriptorList (HID Profile v1.1)
        0x09, 0x02, 0x01, 0x28, 0x00, // HIDParserVersion (v1.0)
        0x09, 0x02, 0x02, 0x28, 0x00, // HIDDeviceSubclass (Keyboard)
        0x09, 0x02, 0x03, 0x28, 0x00, // HIDCountryCode (US)
        0x09, 0x02, 0x04, 0x28, 0x01, // HIDVirtualCable (true)
        0x09, 0x02, 0x05, 0x28, 0x01, // HIDReconnectInitiate (true)
        0x09, 0x02, 0x06, // AttrId: HIDReportDescriptorList
        0x35, 0x00, // DataElementSequence (size placeholder)
        0x22, 0x00, // DataElement: Type: ByteString (size placeholder)
    };

    USHORT cbHidDescriptorList = sizeof(g_hidReportDescriptor) + 2;
    USHORT cbSdpRecord = sizeof(sdpRecordPrefix) + sizeof(g_hidReportDescriptor);

    BYTE* pSdpRecord = (BYTE*)malloc(cbSdpRecord);
    if (!pSdpRecord) {
        closesocket(listenSocket);
        WSACleanup();
        return 1;
    }

    memcpy(pSdpRecord, sdpRecordPrefix, sizeof(sdpRecordPrefix));
    pSdpRecord[1] = (BYTE)(cbSdpRecord - 2);
    pSdpRecord[sizeof(sdpRecordPrefix) - 3] = (BYTE)cbHidDescriptorList;
    pSdpRecord[sizeof(sdpRecordPrefix) - 1] = (BYTE)sizeof(g_hidReportDescriptor);
    memcpy(pSdpRecord + sizeof(sdpRecordPrefix), g_hidReportDescriptor, sizeof(g_hidReportDescriptor));

    BLOB blob = { 0 };
    blob.cbSize = cbSdpRecord;
    blob.pBlobData = pSdpRecord;

    WSAQUERYSET wsaq = { 0 };
    wsaq.dwSize = sizeof(wsaq);
    wsaq.lpszServiceInstanceName = L"Bluetooth Keyboard Emulator";
    wsaq.lpBlob = &blob;
    wsaq.dwNameSpace = NS_BTH;

    if (WSASetService(&wsaq, RNRSERVICE_REGISTER, 0) != 0) {
        free(pSdpRecord);
        closesocket(g_listenSocket);
        WSACleanup();
        return 1;
    }

    // The blob data is copied by WSASetService, so we can free it now.
    free(pSdpRecord);

    if (listen(g_listenSocket, 1) == SOCKET_ERROR) {
        closesocket(g_listenSocket);
        WSACleanup();
        return 1;
    }

    while (g_bRunning)
    {
        g_clientSocket = accept(g_listenSocket, NULL, NULL);
        if (g_clientSocket == INVALID_SOCKET)
        {
            // If the socket was closed, it's a signal to exit.
            if (!g_bRunning)
            {
                break;
            }
            // Otherwise, it's an error.
            continue;
        }
        // We can only handle one connection at a time.
        // A more robust implementation would handle multiple connections
        // or have a more sophisticated connection management strategy.
        while (true)
        {
            char test_buf[1];
            int res = recv(g_clientSocket, test_buf, 1, 0);
            if (res == 0 || res == SOCKET_ERROR)
            {
                closesocket(g_clientSocket);
                g_clientSocket = INVALID_SOCKET;
                break;
            }
        }
    }

    closesocket(listenSocket);
    WSACleanup();

    return 0;
}

void SendPlayPause(SOCKET s)
{
    if (s == INVALID_SOCKET)
    {
        return;
    }

    // This is a HID report for "Play/Pause"
    char report[] = { 0x01 };
    send(s, report, sizeof(report), 0);

    Sleep(100);

    // Release the key
    report[0] = 0x00;
    send(s, report, sizeof(report), 0);
}