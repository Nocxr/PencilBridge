#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <bcrypt.h>
#include <wincrypt.h>
#include <objbase.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cmath>
#include <cctype>
#include <climits>
#include <cstdint>
#include <cstddef>
#include <iterator>
#include <cstdlib>
#include <cwchar>
#include <cstring>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "web_ui.h"
#include "input_protocol.h"
#include "clipboard_codec.h"

#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "uxtheme.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ws2_32.lib")

namespace
{
constexpr UINT WM_APP_STATUS = WM_APP + 1;
constexpr UINT WM_APP_WHITEBOARD = WM_APP + 2;
constexpr UINT WM_APP_CLIP_WHITEBOARD = WM_APP + 3;
constexpr UINT_PTR ID_WHITEBOARD_TIMER = 2002;
constexpr int ID_TARGET_COMBO = 1001;
constexpr int ID_REFRESH_BUTTON = 1002;
constexpr int ID_SELECT_ZONE_BUTTON = 1003;
constexpr int ID_CLEAR_ZONE_BUTTON = 1004;
constexpr int ID_SEND_CLIPBOARD_BUTTON = 1005;
constexpr int ID_AUTO_CLIPBOARD_CHECK = 1006;
constexpr int ID_SELECT_SCREEN_RECT_BUTTON = 1007;
constexpr int ID_WHITEBOARD_TOGGLE = 1008;
constexpr int ID_WHITEBOARD_CLIP = 1009;
constexpr int ID_WHITEBOARD_CLEAR = 1010;
constexpr int ID_COPY_ADDRESS = 1011;
constexpr int ID_FOCUS_TARGET = 1012;
constexpr int ID_CONNECTION_STATE = 1013;
constexpr int ID_CONNECTION_HINT = 1014;
constexpr int ID_TARGET_HEADING = 1015;
constexpr int ID_WHITEBOARD_HEADING = 1016;
constexpr int ID_CLIPBOARD_HEADING = 1017;
constexpr int ID_CLIPBOARD_HINT = 1018;
constexpr int ID_ACTIVITY_HEADING = 1019;
constexpr int ID_URL_EDIT = 1020;
constexpr int ID_ACTIVITY_EDIT = 1021;
constexpr int ID_MAPPING_STATE = 1022;
constexpr int kHostMinWidth = 540;
constexpr int kHostMinHeight = 450;
constexpr UINT_PTR ID_ZONE_TRACK_TIMER = 2001;
constexpr int kPort = 8765;
constexpr wchar_t kZoneSelectClassName[] = L"PencilBridgeZoneSelect";
constexpr wchar_t kZoneOutlineClassName[] = L"PencilBridgeZoneOutline";
constexpr wchar_t kWhiteboardClassName[] = L"PencilBridgeWhiteboardOverlay";

struct WindowEntry
{
    HWND hwnd = nullptr;
    std::wstring label;
};

HWND gMainWindow = nullptr;
HWND gTargetCombo = nullptr;
HWND gUrlText = nullptr;
HWND gStatusText = nullptr;
HWND gZoneText = nullptr;
HWND gAutoClipboardCheck = nullptr;
HWND gZoneSelectWindow = nullptr;
std::atomic<HWND> gZoneOutlineWindow{nullptr};
HWND gZoneOutlineOwner = nullptr;
HWND gWhiteboardWindow = nullptr;
HWND gWhiteboardToggle = nullptr;
HINSTANCE gInstance = nullptr;
HBRUSH gDarkBackgroundBrush = nullptr;
HBRUSH gDarkControlBrush = nullptr;
HFONT gHostFont = nullptr;
HFONT gHostHeadingFont = nullptr;
UINT gHostDpi = 96;
std::vector<std::wstring> gHostActivity;
bool gWindowListInitialized = false;
bool gHostReady = false;
std::atomic<bool> gServerFailed{false};
constexpr COLORREF kMutedText = RGB(157, 168, 184);
constexpr COLORREF kConnectedText = RGB(111, 218, 151);
constexpr COLORREF kWarningText = RGB(246, 190, 111);

constexpr COLORREF kDarkBackground = RGB(17, 19, 24);
constexpr COLORREF kDarkControl = RGB(28, 32, 39);
constexpr COLORREF kDarkText = RGB(228, 231, 236);

std::atomic<bool> gZoneActive{false};
std::atomic<HWND> gZoneTarget{nullptr};
std::atomic<double> gZoneX{0.0};
std::atomic<double> gZoneY{0.0};
std::atomic<double> gZoneWidth{1.0};
std::atomic<double> gZoneHeight{1.0};

std::atomic<bool> gScreenRectActive{false};
std::atomic<int> gScreenRectLeft{0};
std::atomic<int> gScreenRectTop{0};
std::atomic<int> gScreenRectWidth{1};
std::atomic<int> gScreenRectHeight{1};

struct WhiteboardSegment
{
    double x1 = 0.0;
    double y1 = 0.0;
    double x2 = 0.0;
    double y2 = 0.0;
    int width = 4;
    COLORREF color = RGB(255, 70, 60);
};

std::atomic<bool> gWhiteboardActive{false};
std::atomic<int> gWhiteboardBrushSize{7};
std::atomic<COLORREF> gWhiteboardBrushColor{RGB(255, 70, 60)};
std::mutex gWhiteboardMutex;
std::vector<WhiteboardSegment> gWhiteboardSegments;
bool gWhiteboardStrokeActive = false;
double gWhiteboardLastX = 0.0;
double gWhiteboardLastY = 0.0;

bool gSelectingScreenRect = false;
bool gZoneDragging = false;
POINT gZoneDragStart{};
POINT gZoneDragCurrent{};

std::vector<WindowEntry> gWindows;
std::atomic<HWND> gTargetWindow{nullptr};
std::atomic<bool> gRunning{true};
std::atomic<SOCKET> gListenSocket{INVALID_SOCKET};
std::atomic<SOCKET> gWebSocketClient{INVALID_SOCKET};
std::mutex gWebSocketSendMutex;
std::mutex gOpenClientSocketsMutex;
std::vector<SOCKET> gOpenClientSockets;
std::thread gServerThread;
std::thread gOutboundThread;
std::mutex gSessionMutex;
std::atomic<uint64_t> gSessionGeneration{0};
std::mutex gOutboundMutex;
std::condition_variable gOutboundReady;
HBITMAP gPendingClipboard = nullptr;
uint64_t gPendingClipboardSession = 0;
bool gStatePending = false;
std::atomic<int> gMappingWidth{0};
std::atomic<int> gMappingHeight{0};
DWORD gUiThreadId = 0;
constexpr size_t kMaxWhiteboardSegments = 250000;
size_t gWhiteboardClearGeneration = 0;
std::atomic<bool> gAutoSendClipboard{true};
std::atomic<bool> gIgnoreNextClipboardUpdate{false};

HSYNTHETICPOINTERDEVICE gPenDevice = nullptr;
// The outer input dispatch lock also protects mapping snapshots and state release.
std::recursive_mutex gInputMutex;
bool gPenDown = false;
bool gPenInRange = false;
POINT gLastPenScreenPoint{};
int gLastPenTiltX = 0;
int gLastPenTiltY = 0;

struct TargetGeometry
{
    HWND target = nullptr;
    POINT origin{};
    int width = 0;
    int height = 0;
    bool valid = false;
};

TargetGeometry gPenTargetGeometry;
std::atomic<int> gVirtualDesktopX{0};
std::atomic<int> gVirtualDesktopY{0};
std::atomic<int> gVirtualDesktopWidth{1};
std::atomic<int> gVirtualDesktopHeight{1};

bool gTouchDown = false;
int gActiveTouchPointer = -1;
bool gTouchInjectionReady = false;

struct GestureTouchState
{
    int id = -1;
    UINT32 injectedId = 0;
    POINT point{};
    bool active = false;
    bool primary = false;
};

std::array<GestureTouchState, 4> gGestureTouches{};

int HostDip(int value)
{
    return MulDiv(value, static_cast<int>(gHostDpi), 96);
}

void AppendHostActivity(const std::wstring& message)
{
    if (!gStatusText || message.empty()) return;
    SYSTEMTIME time{};
    GetLocalTime(&time);
    wchar_t stamp[16]{};
    std::swprintf(stamp, std::size(stamp), L"%02u:%02u:%02u", static_cast<unsigned>(time.wHour),
        static_cast<unsigned>(time.wMinute), static_cast<unsigned>(time.wSecond));
    gHostActivity.push_back(std::wstring(stamp) + L"  " + message);
    if (gHostActivity.size() > 24) gHostActivity.erase(gHostActivity.begin());
    std::wstring combined;
    for (const auto& entry : gHostActivity)
    {
        if (!combined.empty()) combined += L"\r\n";
        combined += entry;
    }
    SetWindowTextW(gStatusText, combined.c_str());
    SendMessageW(gStatusText, EM_SETSEL, static_cast<WPARAM>(combined.size()), static_cast<LPARAM>(combined.size()));
    SendMessageW(gStatusText, EM_SCROLLCARET, 0, 0);
}

void ApplyDarkWindowTheme(HWND hwnd)
{
    if (!hwnd)
    {
        return;
    }

    const BOOL dark = TRUE;
    constexpr DWMWINDOWATTRIBUTE kUseImmersiveDarkMode =
        static_cast<DWMWINDOWATTRIBUTE>(20);
    DwmSetWindowAttribute(
        hwnd,
        kUseImmersiveDarkMode,
        &dark,
        sizeof(dark));
    SetWindowTheme(hwnd, L"DarkMode_Explorer", nullptr);
}

void ApplyDarkControlTheme(HWND hwnd)
{
    if (!hwnd)
    {
        return;
    }

    SetWindowTheme(hwnd, L"DarkMode_Explorer", nullptr);
    SendMessageW(hwnd, WM_THEMECHANGED, 0, 0);
}

void RegisterOpenClientSocket(SOCKET socket)
{
    std::lock_guard lock(gOpenClientSocketsMutex);
    gOpenClientSockets.push_back(socket);
}

void UnregisterOpenClientSocket(SOCKET socket)
{
    std::lock_guard lock(gOpenClientSocketsMutex);
    const auto it = std::find(
        gOpenClientSockets.begin(),
        gOpenClientSockets.end(),
        socket);
    if (it != gOpenClientSockets.end())
    {
        gOpenClientSockets.erase(it);
    }
}

void ShutdownOpenClientSockets()
{
    std::lock_guard lock(gOpenClientSocketsMutex);
    for (SOCKET socket : gOpenClientSockets)
    {
        if (socket != INVALID_SOCKET)
        {
            shutdown(socket, SD_BOTH);
        }
    }
}

void PostStatus(const std::wstring& message)
{
    if (!gMainWindow)
    {
        return;
    }

    auto* copy = new std::wstring(message);
    if (!PostMessageW(gMainWindow, WM_APP_STATUS, 0, reinterpret_cast<LPARAM>(copy)))
    {
        delete copy;
    }
}

std::wstring GetProcessName(HWND hwnd)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (!pid)
    {
        return {};
    }

    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process)
    {
        return {};
    }

    wchar_t path[1024]{};
    DWORD size = static_cast<DWORD>(std::size(path));
    std::wstring result;
    if (QueryFullProcessImageNameW(process, 0, path, &size))
    {
        std::wstring full(path, size);
        const size_t slash = full.find_last_of(L"\\/");
        result = slash == std::wstring::npos ? full : full.substr(slash + 1);
    }
    CloseHandle(process);
    return result;
}

BOOL CALLBACK EnumWindowsProc(HWND hwnd, LPARAM)
{
    if (hwnd == gMainWindow || !IsWindowVisible(hwnd) ||
        (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW))
    {
        return TRUE;
    }

    const int titleLength = GetWindowTextLengthW(hwnd);
    if (titleLength <= 0)
    {
        return TRUE;
    }

    std::wstring title(static_cast<size_t>(titleLength) + 1, L'\0');
    const int copied = GetWindowTextW(hwnd, title.data(), titleLength + 1);
    if (copied <= 0)
    {
        return TRUE;
    }
    title.resize(static_cast<size_t>(copied));

    const std::wstring processName = GetProcessName(hwnd);
    std::wstring label = title;
    if (!processName.empty())
    {
        label += L"  —  ";
        label += processName;
    }

    gWindows.push_back({hwnd, std::move(label)});
    return TRUE;
}

void ReleaseActiveInputState();
void ClearZone();
void SetZoneStatusText();
void UpdateZoneOutline();
void BeginZoneSelection();
void BeginScreenRectSelection();
void UpdateWhiteboardOverlay();
void SetWhiteboardActive(bool active);
void ClearWhiteboardInk();
void ClipWhiteboardToClipboard();

bool ActivateTargetWindow(HWND target)
{
    if (!target || !IsWindow(target))
    {
        return false;
    }

    if (IsIconic(target))
    {
        ShowWindowAsync(target, SW_RESTORE);
    }

    BringWindowToTop(target);
    SetForegroundWindow(target);
    return IsWindowVisible(target) != FALSE;
}

void SelectComboIndex(int index, bool activate)
{
    if (index < 0 || index >= static_cast<int>(gWindows.size()))
    {
        ReleaseActiveInputState();
        gTargetWindow.store(nullptr);
        return;
    }

    const HWND target = gWindows[static_cast<size_t>(index)].hwnd;
    std::lock_guard lock(gInputMutex);
    if (gTargetWindow.load() != target) ReleaseActiveInputState();
    const HWND previousTarget = gTargetWindow.exchange(target);

    if (previousTarget && previousTarget != target &&
        gZoneActive.load(std::memory_order_relaxed))
    {
        ClearZone();
    }

    if (activate)
    {
        ActivateTargetWindow(target);
    }

    SetZoneStatusText();
    AppendHostActivity((activate ? L"Focused: " : L"Target: ") +
        gWindows[static_cast<size_t>(index)].label);
}

void RefreshWindows()
{
    const HWND previous = gTargetWindow.load();

    gWindows.clear();
    SendMessageW(gTargetCombo, CB_RESETCONTENT, 0, 0);
    EnumWindows(EnumWindowsProc, 0);
    // Preserve the original startup choice (topmost eligible window) when sorting.
    const HWND preferred = previous ? previous :
        !gWindowListInitialized && !gWindows.empty() ? gWindows.front().hwnd : nullptr;
    std::stable_sort(gWindows.begin(), gWindows.end(), [](const WindowEntry& a, const WindowEntry& b) {
        return CompareStringOrdinal(a.label.c_str(), -1, b.label.c_str(), -1, TRUE) == CSTR_LESS_THAN;
    });

    int desiredIndex = -1;
    for (size_t i = 0; i < gWindows.size(); ++i)
    {
        SendMessageW(gTargetCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(gWindows[i].label.c_str()));
        if (gWindows[i].hwnd == preferred)
        {
            desiredIndex = static_cast<int>(i);
        }
    }

    gWindowListInitialized = true;
    if (desiredIndex >= 0)
    {
        SendMessageW(gTargetCombo, CB_SETCURSEL, desiredIndex, 0);
        SelectComboIndex(desiredIndex, false);
    }
    else
    {
        ReleaseActiveInputState();
        gTargetWindow.store(nullptr);
        if (gZoneActive.load() && !gScreenRectActive.load()) ClearZone();
        SetZoneStatusText();
        AppendHostActivity(gWindows.empty() ? L"No eligible target windows found." : L"Choose a target window from the list.");
    }
}

std::string GetLocalIPv4()
{
    char hostname[256]{};
    if (gethostname(hostname, static_cast<int>(sizeof(hostname))) == SOCKET_ERROR)
    {
        return "127.0.0.1";
    }

    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    addrinfo* results = nullptr;
    if (getaddrinfo(hostname, nullptr, &hints, &results) != 0)
    {
        return "127.0.0.1";
    }

    std::string best = "127.0.0.1";
    for (addrinfo* it = results; it; it = it->ai_next)
    {
        auto* addr = reinterpret_cast<sockaddr_in*>(it->ai_addr);
        char buffer[INET_ADDRSTRLEN]{};
        if (!inet_ntop(AF_INET, &addr->sin_addr, buffer, static_cast<DWORD>(sizeof(buffer))))
        {
            continue;
        }

        std::string candidate(buffer);
        if (candidate.rfind("127.", 0) == 0)
        {
            continue;
        }

        if (candidate.rfind("192.168.", 0) == 0 ||
            candidate.rfind("10.", 0) == 0 ||
            candidate.rfind("172.", 0) == 0)
        {
            best = candidate;
            break;
        }

        if (best == "127.0.0.1")
        {
            best = candidate;
        }
    }

    freeaddrinfo(results);
    return best;
}

bool SendAll(SOCKET socket, const char* data, size_t size)
{
    size_t sent = 0;
    while (sent < size)
    {
        const int chunk =
            send(
                socket,
                data + sent,
                static_cast<int>(
                    std::min<size_t>(
                        size - sent,
                        static_cast<size_t>(INT_MAX))),
                0);
        if (chunk <= 0)
        {
            return false;
        }
        sent += static_cast<size_t>(chunk);
    }
    return true;
}

int RecvSome(SOCKET socket, char* data, int size)
{
    return recv(socket, data, size, 0);
}

bool SendAll(SOCKET socket, const std::string& data)
{
    return SendAll(socket, data.data(), data.size());
}

std::string Trim(std::string value)
{
    while (!value.empty() && (value.front() == ' ' || value.front() == '\t' || value.front() == '\r' || value.front() == '\n'))
    {
        value.erase(value.begin());
    }
    while (!value.empty() && (value.back() == ' ' || value.back() == '\t' || value.back() == '\r' || value.back() == '\n'))
    {
        value.pop_back();
    }
    return value;
}

std::string ToLower(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c)
    {
        return static_cast<char>(std::tolower(c));
    });
    return value;
}

std::string GetHeaderValue(const std::string& request, const std::string& wantedName)
{
    std::istringstream stream(request);
    std::string line;
    const std::string wanted = ToLower(wantedName);

    while (std::getline(stream, line))
    {
        const size_t colon = line.find(':');
        if (colon == std::string::npos)
        {
            continue;
        }

        if (ToLower(Trim(line.substr(0, colon))) == wanted)
        {
            return Trim(line.substr(colon + 1));
        }
    }
    return {};
}

std::string MakeWebSocketAccept(const std::string& key)
{
    constexpr char kGuid[] = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    const std::string input = key + kGuid;

    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE hashHandle = nullptr;
    DWORD objectLength = 0;
    DWORD bytes = 0;
    std::vector<UCHAR> hashObject;
    std::array<UCHAR, 20> digest{};

    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA1_ALGORITHM, nullptr, 0) < 0)
    {
        return {};
    }

    if (BCryptGetProperty(
            algorithm,
            BCRYPT_OBJECT_LENGTH,
            reinterpret_cast<PUCHAR>(&objectLength),
            sizeof(objectLength),
            &bytes,
            0) < 0)
    {
        BCryptCloseAlgorithmProvider(algorithm, 0);
        return {};
    }

    hashObject.resize(objectLength);
    if (BCryptCreateHash(
            algorithm,
            &hashHandle,
            hashObject.data(),
            static_cast<ULONG>(hashObject.size()),
            nullptr,
            0,
            0) < 0)
    {
        BCryptCloseAlgorithmProvider(algorithm, 0);
        return {};
    }

    const NTSTATUS hashStatus = BCryptHashData(
        hashHandle,
        reinterpret_cast<PUCHAR>(const_cast<char*>(input.data())),
        static_cast<ULONG>(input.size()),
        0);

    const NTSTATUS finishStatus = hashStatus < 0
        ? hashStatus
        : BCryptFinishHash(hashHandle, digest.data(), static_cast<ULONG>(digest.size()), 0);

    BCryptDestroyHash(hashHandle);
    BCryptCloseAlgorithmProvider(algorithm, 0);

    if (finishStatus < 0)
    {
        return {};
    }

    DWORD outputChars = 0;
    if (!CryptBinaryToStringA(
            digest.data(),
            static_cast<DWORD>(digest.size()),
            CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF,
            nullptr,
            &outputChars))
    {
        return {};
    }

    std::string encoded(outputChars, '\0');
    if (!CryptBinaryToStringA(
            digest.data(),
            static_cast<DWORD>(digest.size()),
            CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF,
            encoded.data(),
            &outputChars))
    {
        return {};
    }

    while (!encoded.empty() && encoded.back() == '\0')
    {
        encoded.pop_back();
    }
    return encoded;
}

bool RecvExact(SOCKET socket, uint8_t* data, size_t size)
{
    size_t received = 0;
    while (received < size && gRunning.load())
    {
        const int chunk =
            RecvSome(
                socket,
                reinterpret_cast<char*>(data + received),
                static_cast<int>(
                    std::min<size_t>(
                        size - received,
                        static_cast<size_t>(INT_MAX))));
        if (chunk <= 0)
        {
            return false;
        }
        received += static_cast<size_t>(chunk);
    }
    return received == size;
}

bool SendWebSocketFrameBytes(
    SOCKET socket,
    uint8_t opcode,
    const uint8_t* payload,
    size_t payloadSize)
{
    std::vector<uint8_t> header;
    header.reserve(10);
    header.push_back(static_cast<uint8_t>(0x80 | (opcode & 0x0F)));

    if (payloadSize <= 125)
    {
        header.push_back(static_cast<uint8_t>(payloadSize));
    }
    else if (payloadSize <= 65535)
    {
        header.push_back(126);
        header.push_back(static_cast<uint8_t>((payloadSize >> 8) & 0xFF));
        header.push_back(static_cast<uint8_t>(payloadSize & 0xFF));
    }
    else
    {
        header.push_back(127);
        const uint64_t length = static_cast<uint64_t>(payloadSize);
        for (int shift = 56; shift >= 0; shift -= 8)
        {
            header.push_back(static_cast<uint8_t>((length >> shift) & 0xFF));
        }
    }

    if (!SendAll(socket, reinterpret_cast<const char*>(header.data()), header.size()))
    {
        return false;
    }

    return payloadSize == 0 ||
           SendAll(socket, reinterpret_cast<const char*>(payload), payloadSize);
}

bool SendWebSocketFrame(SOCKET socket, uint8_t opcode, const std::string& payload)
{
    return SendWebSocketFrameBytes(
        socket,
        opcode,
        reinterpret_cast<const uint8_t*>(payload.data()),
        payload.size());
}

void SendWhiteboardStateToBrowser()
{
    {
        std::lock_guard lock(gOutboundMutex);
        gStatePending = true;
    }
    gOutboundReady.notify_one();
}

HBITMAP CopyClipboardBitmap()
{
    if (!OpenClipboard(gMainWindow))
    {
        return nullptr;
    }

    HBITMAP result = nullptr;
    if (IsClipboardFormatAvailable(CF_BITMAP))
    {
        HBITMAP source = static_cast<HBITMAP>(GetClipboardData(CF_BITMAP));
        if (source)
        {
            result = static_cast<HBITMAP>(CopyImage(
                source,
                IMAGE_BITMAP,
                0,
                0,
                LR_CREATEDIBSECTION));
        }
    }

    CloseClipboard();
    return result;
}

HGLOBAL CopyBytesToGlobal(const uint8_t* bytes, size_t size)
{
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, size);
    if (!memory)
    {
        return nullptr;
    }

    void* target = GlobalLock(memory);
    if (!target)
    {
        GlobalFree(memory);
        return nullptr;
    }

    std::memcpy(target, bytes, size);
    GlobalUnlock(memory);
    return memory;
}

bool PutPngOnClipboard(const uint8_t* png, size_t pngSize)
{
    HGLOBAL dib = nullptr;
    if (!DecodePngToDibV5(png, pngSize, dib))
    {
        return false;
    }

    HGLOBAL pngGlobal = CopyBytesToGlobal(png, pngSize);
    const UINT pngFormat = RegisterClipboardFormatW(L"PNG");

    if (!OpenClipboard(gMainWindow))
    {
        GlobalFree(dib);
        if (pngGlobal) GlobalFree(pngGlobal);
        return false;
    }

    gIgnoreNextClipboardUpdate.store(true, std::memory_order_relaxed);
    EmptyClipboard();

    const bool dibSet = SetClipboardData(CF_DIBV5, dib) != nullptr;
    if (!dibSet)
    {
        GlobalFree(dib);
    }

    bool pngSet = false;
    if (pngGlobal && pngFormat != 0)
    {
        pngSet = SetClipboardData(pngFormat, pngGlobal) != nullptr;
        if (!pngSet)
        {
            GlobalFree(pngGlobal);
        }
    }
    else if (pngGlobal)
    {
        GlobalFree(pngGlobal);
    }

    CloseClipboard();
    return dibSet || pngSet;
}

void SendClipboardToIpad()
{
    if (gWebSocketClient.load() == INVALID_SOCKET)
    {
        PostStatus(L"No connected iPad.");
        return;
    }
    const uint64_t session = gSessionGeneration.load();
    HBITMAP bitmap = CopyClipboardBitmap();
    if (!bitmap)
    {
        PostStatus(L"Clipboard does not contain a bitmap image.");
        return;
    }
    {
        std::lock_guard lock(gOutboundMutex);
        if (gPendingClipboard) DeleteObject(gPendingClipboard);
        gPendingClipboard = bitmap;
        gPendingClipboardSession = session;
    }
    gOutboundReady.notify_one();
}

void OutboundMain()
{
    for (;;)
    {
        HBITMAP bitmap = nullptr;
        uint64_t session = 0;
        bool state = false;
        {
            std::unique_lock lock(gOutboundMutex);
            gOutboundReady.wait(lock, [] {
                return !gRunning.load() || gPendingClipboard || gStatePending;
            });
            if (!gRunning.load())
            {
                if (gPendingClipboard) DeleteObject(gPendingClipboard);
                gPendingClipboard = nullptr;
                return;
            }
            bitmap = gPendingClipboard;
            gPendingClipboard = nullptr;
            session = gPendingClipboardSession;
            state = gStatePending;
            gStatePending = false;
        }
        if (state)
        {
            std::lock_guard lock(gWebSocketSendMutex);
            const SOCKET socket = gWebSocketClient.load();
            if (socket != INVALID_SOCKET)
            {
                SendWebSocketFrame(socket, 0x1, gWhiteboardActive.load() ?
                    "state,whiteboard,1" : "state,whiteboard,0");
                SendWebSocketFrame(socket, 0x1, "state,mapping," +
                    std::to_string(gMappingWidth.load()) + "," +
                    std::to_string(gMappingHeight.load()));
            }
        }
        if (!bitmap) continue;
        std::vector<uint8_t> png;
        const bool encoded = EncodeBitmapToPng(bitmap, png);
        DeleteObject(bitmap);
        if (!encoded)
        {
            PostStatus(L"Could not encode clipboard image.");
            continue;
        }
        std::lock_guard lock(gWebSocketSendMutex);
        const SOCKET socket = gWebSocketClient.load();
        if (socket != INVALID_SOCKET && session == gSessionGeneration.load())
        {
            if (SendWebSocketFrameBytes(socket, 0x2, png.data(), png.size()))
                PostStatus(L"Clipboard image sent to iPad for markup.");
            else
                shutdown(socket, SD_BOTH);
        }
    }
}

HWND TopLevelWindowAtPoint(POINT point)
{
    const HWND window = WindowFromPoint(point);
    if (!window)
    {
        return nullptr;
    }

    const HWND root = GetAncestor(window, GA_ROOT);
    return root ? root : window;
}

bool PointBelongsToTarget(POINT point, HWND target)
{
    const HWND top = TopLevelWindowAtPoint(point);
    if (top == target)
    {
        return true;
    }

    // The persistent zone outline is click-through, but WindowFromPoint can still
    // report it on some systems. Treat its thin border as belonging to its owner.
    return top == gZoneOutlineWindow &&
           gZoneActive.load(std::memory_order_relaxed) &&
           gZoneTarget.load(std::memory_order_relaxed) == target;
}

bool CaptureTargetGeometry(HWND target, TargetGeometry& geometry)
{
    if (!target || !IsWindow(target) || !IsWindowVisible(target) || IsIconic(target))
    {
        geometry.valid = false;
        return false;
    }

    RECT client{};
    if (!GetClientRect(target, &client))
    {
        geometry.valid = false;
        return false;
    }

    const int width = client.right - client.left;
    const int height = client.bottom - client.top;
    if (width <= 1 || height <= 1)
    {
        geometry.valid = false;
        return false;
    }

    POINT origin{0, 0};
    if (!ClientToScreen(target, &origin))
    {
        geometry.valid = false;
        return false;
    }

    geometry.target = target;
    geometry.origin = origin;
    geometry.width = width;
    geometry.height = height;
    geometry.valid = true;
    return true;
}

bool MapWithGeometry(
    const TargetGeometry& geometry,
    double normalizedX,
    double normalizedY,
    POINT& outPoint,
    HWND& outTarget)
{
    if (!geometry.valid || !geometry.target)
    {
        return false;
    }

    normalizedX = std::clamp(normalizedX, 0.0, 1.0);
    normalizedY = std::clamp(normalizedY, 0.0, 1.0);

    if (gZoneActive.load(std::memory_order_relaxed) &&
        gZoneTarget.load(std::memory_order_relaxed) == geometry.target)
    {
        const double zoneX = gZoneX.load(std::memory_order_relaxed);
        const double zoneY = gZoneY.load(std::memory_order_relaxed);
        const double zoneWidth = gZoneWidth.load(std::memory_order_relaxed);
        const double zoneHeight = gZoneHeight.load(std::memory_order_relaxed);
        normalizedX = zoneX + normalizedX * zoneWidth;
        normalizedY = zoneY + normalizedY * zoneHeight;
    }

    outPoint.x =
        geometry.origin.x +
        static_cast<LONG>(std::lround(normalizedX * static_cast<double>(geometry.width - 1)));
    outPoint.y =
        geometry.origin.y +
        static_cast<LONG>(std::lround(normalizedY * static_cast<double>(geometry.height - 1)));
    outTarget = geometry.target;
    return true;
}

bool GetCurrentMappingRect(RECT& rect)
{
    if (gScreenRectActive.load(std::memory_order_relaxed))
    {
        const int left =
            gScreenRectLeft.load(std::memory_order_relaxed);
        const int top =
            gScreenRectTop.load(std::memory_order_relaxed);
        const int width = std::max(
            1,
            gScreenRectWidth.load(std::memory_order_relaxed));
        const int height = std::max(
            1,
            gScreenRectHeight.load(std::memory_order_relaxed));

        rect = {
            left,
            top,
            left + width,
            top + height
        };
        return true;
    }

    TargetGeometry geometry;
    const HWND target = gTargetWindow.load();
    if (!CaptureTargetGeometry(target, geometry))
    {
        return false;
    }

    double leftN = 0.0;
    double topN = 0.0;
    double widthN = 1.0;
    double heightN = 1.0;

    if (gZoneActive.load(std::memory_order_relaxed) &&
        gZoneTarget.load(std::memory_order_relaxed) == target)
    {
        leftN = gZoneX.load(std::memory_order_relaxed);
        topN = gZoneY.load(std::memory_order_relaxed);
        widthN = gZoneWidth.load(std::memory_order_relaxed);
        heightN = gZoneHeight.load(std::memory_order_relaxed);
    }

    rect.left =
        geometry.origin.x +
        static_cast<LONG>(std::lround(
            leftN * static_cast<double>(geometry.width)));
    rect.top =
        geometry.origin.y +
        static_cast<LONG>(std::lround(
            topN * static_cast<double>(geometry.height)));
    rect.right =
        geometry.origin.x +
        static_cast<LONG>(std::lround(
            (leftN + widthN) * static_cast<double>(geometry.width)));
    rect.bottom =
        geometry.origin.y +
        static_cast<LONG>(std::lround(
            (topN + heightN) * static_cast<double>(geometry.height)));

    return rect.right > rect.left && rect.bottom > rect.top;
}

bool MapToScreenRect(
    double normalizedX,
    double normalizedY,
    POINT& outPoint,
    HWND& outTarget)
{
    if (!gScreenRectActive.load(std::memory_order_relaxed))
    {
        return false;
    }

    const int left = gScreenRectLeft.load(std::memory_order_relaxed);
    const int top = gScreenRectTop.load(std::memory_order_relaxed);
    const int width = std::max(
        1,
        gScreenRectWidth.load(std::memory_order_relaxed));
    const int height = std::max(
        1,
        gScreenRectHeight.load(std::memory_order_relaxed));

    normalizedX = std::clamp(normalizedX, 0.0, 1.0);
    normalizedY = std::clamp(normalizedY, 0.0, 1.0);

    outPoint.x =
        left +
        static_cast<LONG>(std::lround(
            normalizedX * static_cast<double>(width - 1)));
    outPoint.y =
        top +
        static_cast<LONG>(std::lround(
            normalizedY * static_cast<double>(height - 1)));
    outTarget = nullptr;
    return true;
}

bool MapToTarget(double normalizedX, double normalizedY, POINT& outPoint, HWND& outTarget)
{
    if (gScreenRectActive.load(std::memory_order_relaxed))
    {
        return MapToScreenRect(
            normalizedX,
            normalizedY,
            outPoint,
            outTarget);
    }

    TargetGeometry geometry;
    if (!CaptureTargetGeometry(gTargetWindow.load(), geometry))
    {
        return false;
    }

    return MapWithGeometry(geometry, normalizedX, normalizedY, outPoint, outTarget);
}

bool MapPenToTarget(
    const InputEvent& event,
    POINT& outPoint,
    HWND& outTarget)
{
    if (gScreenRectActive.load(std::memory_order_relaxed))
    {
        return MapToScreenRect(
            event.x,
            event.y,
            outPoint,
            outTarget);
    }

    const HWND selectedTarget = gTargetWindow.load();

    if (gPenDown && (!selectedTarget || !IsWindow(selectedTarget) || !IsWindowVisible(selectedTarget)))
    {
        ReleaseActiveInputState();
        return false;
    }
    if (event.phase == 'd' ||
        !gPenDown ||
        !gPenTargetGeometry.valid ||
        gPenTargetGeometry.target != selectedTarget)
    {
        if (!CaptureTargetGeometry(selectedTarget, gPenTargetGeometry))
        {
            return false;
        }
    }

    return MapWithGeometry(
        gPenTargetGeometry,
        event.x,
        event.y,
        outPoint,
        outTarget);
}

void RefreshVirtualDesktopGeometry()
{
    gVirtualDesktopX.store(GetSystemMetrics(SM_XVIRTUALSCREEN), std::memory_order_relaxed);
    gVirtualDesktopY.store(GetSystemMetrics(SM_YVIRTUALSCREEN), std::memory_order_relaxed);
    gVirtualDesktopWidth.store(
        std::max(1, GetSystemMetrics(SM_CXVIRTUALSCREEN)),
        std::memory_order_relaxed);
    gVirtualDesktopHeight.store(
        std::max(1, GetSystemMetrics(SM_CYVIRTUALSCREEN)),
        std::memory_order_relaxed);
}

POINT ToSyntheticPenPoint(POINT screenPoint)
{
    const int virtualX = gVirtualDesktopX.load(std::memory_order_relaxed);
    const int virtualY = gVirtualDesktopY.load(std::memory_order_relaxed);
    const int virtualWidth = gVirtualDesktopWidth.load(std::memory_order_relaxed);
    const int virtualHeight = gVirtualDesktopHeight.load(std::memory_order_relaxed);

    POINT result{
        screenPoint.x - virtualX,
        screenPoint.y - virtualY
    };

    result.x = std::clamp<LONG>(result.x, 0, virtualWidth - 1);
    result.y = std::clamp<LONG>(result.y, 0, virtualHeight - 1);
    return result;
}

bool InjectPenPacket(
    POINT screenPoint,
    POINTER_FLAGS pointerFlags,
    UINT32 pressure,
    int tiltX,
    int tiltY)
{
    POINTER_TYPE_INFO info{};
    info.type = PT_PEN;

    POINTER_PEN_INFO& pen = info.penInfo;
    pen.pointerInfo.pointerType = PT_PEN;
    pen.pointerInfo.pointerId = 1;
    pen.pointerInfo.pointerFlags = pointerFlags;
    pen.pointerInfo.ptPixelLocation = ToSyntheticPenPoint(screenPoint);
    pen.penMask = static_cast<PEN_MASK>(PEN_MASK_PRESSURE | PEN_MASK_TILT_X | PEN_MASK_TILT_Y);
    pen.penFlags = PEN_FLAG_NONE;
    pen.pressure = std::min<UINT32>(pressure, 1024);
    pen.tiltX = std::clamp(tiltX, -90, 90);
    pen.tiltY = std::clamp(tiltY, -90, 90);

    if (!InjectSyntheticPointerInput(gPenDevice, &info, 1))
    {
        const DWORD error = GetLastError();
        PostStatus(L"Synthetic pen injection failed. GetLastError=" + std::to_wstring(error));
        return false;
    }

    gLastPenScreenPoint = screenPoint;
    gLastPenTiltX = pen.tiltX;
    gLastPenTiltY = pen.tiltY;
    return true;
}

void InjectPen(const InputEvent& event, POINT point, HWND target)
{
    if (!gPenDevice)
    {
        return;
    }

    std::lock_guard lock(gInputMutex);

    if (event.phase == 'h')
    {
        if (!gPenDown && (gScreenRectActive.load() || PointBelongsToTarget(point, target)))
        {
            if (InjectPenPacket(point, POINTER_FLAG_UPDATE | POINTER_FLAG_INRANGE,
                    0, event.tiltX, event.tiltY))
                gPenInRange = true;
        }
        return;
    }
    if (event.phase == 'l')
    {
        if (!gPenDown && gPenInRange)
        {
            InjectPenPacket(gLastPenScreenPoint, POINTER_FLAG_UP, 0,
                gLastPenTiltX, gLastPenTiltY);
            gPenInRange = false;
        }
        return;
    }

    if (event.phase == 'd')
    {
        // Treat every fresh browser DOWN as authoritative. If an UP/CANCEL was
        // lost anywhere in Safari/network delivery, release the old synthetic
        // stroke before beginning the new one. Injecting DOWN while already down
        // can cause Windows Ink to drop the entire next stroke.
        if (gPenDown)
        {
            InjectPenPacket(
                gLastPenScreenPoint,
                POINTER_FLAG_UP | POINTER_FLAG_INRANGE,
                0,
                gLastPenTiltX,
                gLastPenTiltY);
            InjectPenPacket(
                gLastPenScreenPoint,
                POINTER_FLAG_UP,
                0,
                gLastPenTiltX,
                gLastPenTiltY);
            gPenDown = false;
            gPenInRange = false;
        }

        if (!gScreenRectActive.load(std::memory_order_relaxed))
        {
            ActivateTargetWindow(target);
            if (!PointBelongsToTarget(point, target))
            {
                PostStatus(L"Input blocked: selected target is not visible at the mapped pen position.");
                return;
            }
        }

        // Windows Ink behaves more reliably when a pen enters range before first contact.
        if (!gPenInRange)
        {
            if (!InjectPenPacket(
                    point,
                    POINTER_FLAG_UPDATE | POINTER_FLAG_INRANGE,
                    0,
                    event.tiltX,
                    event.tiltY))
            {
                return;
            }
            gPenInRange = true;
        }

        UINT32 pressure = static_cast<UINT32>(std::lround(event.pressure * 1024.0));
        if (pressure == 0)
        {
            pressure = 1;
        }

        if (InjectPenPacket(
                point,
                POINTER_FLAG_DOWN | POINTER_FLAG_INRANGE | POINTER_FLAG_INCONTACT,
                pressure,
                event.tiltX,
                event.tiltY))
        {
            gPenDown = true;
            gPenInRange = true;
        }
        return;
    }

    if (event.phase == 'm')
    {
        if (!gPenDown)
        {
            return;
        }

        // Once a validated DOWN starts, keep ownership of the stroke until UP/CANCEL.
        // Re-hit-testing every move can break continuous strokes on transient overlays.
        UINT32 pressure = static_cast<UINT32>(std::lround(event.pressure * 1024.0));
        if (pressure == 0)
        {
            pressure = 1;
        }

        InjectPenPacket(
            point,
            POINTER_FLAG_UPDATE | POINTER_FLAG_INRANGE | POINTER_FLAG_INCONTACT,
            pressure,
            event.tiltX,
            event.tiltY);
        return;
    }

    if (event.phase == 'u' || event.phase == 'c')
    {
        if (!gPenDown)
        {
            return;
        }

        // Lift while still in range, then leave range completely.
        const bool lifted = InjectPenPacket(
            point,
            POINTER_FLAG_UP | POINTER_FLAG_INRANGE,
            0,
            event.tiltX,
            event.tiltY);

        if (lifted)
        {
            InjectPenPacket(
                point,
                POINTER_FLAG_UP,
                0,
                event.tiltX,
                event.tiltY);
        }

        gPenDown = false;
        gPenInRange = false;
        gPenTargetGeometry.valid = false;
    }
}


void SendKeyboardShortcut(WORD key)
{
    const bool screenRectMode =
        gScreenRectActive.load(std::memory_order_relaxed);
    const HWND target = gTargetWindow.load();

    if (!screenRectMode &&
        (!target || !IsWindow(target)))
    {
        return;
    }

    std::lock_guard lock(gInputMutex);

    // Window/zone mode deliberately targets the selected app. Screen Rect mode
    // is desktop-global, so leave focus alone and send the shortcut to whatever
    // window the user currently has active.
    if (!screenRectMode)
    {
        ActivateTargetWindow(target);
        if (GetAncestor(GetForegroundWindow(), GA_ROOT) != target) return;
    }

    std::array<INPUT, 4> inputs{};
    inputs[0].type = INPUT_KEYBOARD;
    inputs[0].ki.wVk = VK_CONTROL;
    inputs[1].type = INPUT_KEYBOARD;
    inputs[1].ki.wVk = key;
    inputs[2].type = INPUT_KEYBOARD;
    inputs[2].ki.wVk = key;
    inputs[2].ki.dwFlags = KEYEVENTF_KEYUP;
    inputs[3].type = INPUT_KEYBOARD;
    inputs[3].ki.wVk = VK_CONTROL;
    inputs[3].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT));
}

void SendCtrlWheelZoom(int steps, double normalizedX, double normalizedY)
{
    if (steps == 0)
    {
        return;
    }

    POINT point{};
    HWND target = nullptr;
    if (!MapToTarget(
            normalizedX,
            normalizedY,
            point,
            target))
    {
        return;
    }

    std::lock_guard lock(gInputMutex);

    if (!gScreenRectActive.load(std::memory_order_relaxed))
    {
        ActivateTargetWindow(target);
        if (!PointBelongsToTarget(point, target)) return;
    }

    SetCursorPos(point.x, point.y);

    INPUT ctrlDown{};
    ctrlDown.type = INPUT_KEYBOARD;
    ctrlDown.ki.wVk = VK_CONTROL;

    INPUT wheel{};
    wheel.type = INPUT_MOUSE;
    wheel.mi.dwFlags = MOUSEEVENTF_WHEEL;
    wheel.mi.mouseData = static_cast<DWORD>(
        static_cast<LONG>(std::clamp(steps, -8, 8) * WHEEL_DELTA));

    INPUT ctrlUp{};
    ctrlUp.type = INPUT_KEYBOARD;
    ctrlUp.ki.wVk = VK_CONTROL;
    ctrlUp.ki.dwFlags = KEYEVENTF_KEYUP;

    std::array<INPUT, 3> inputs{
        ctrlDown,
        wheel,
        ctrlUp};
    SendInput(
        static_cast<UINT>(inputs.size()),
        inputs.data(),
        sizeof(INPUT));
}

bool ProcessCommandMessage(std::string_view message)
{
    constexpr std::string_view zoomPrefix = "cmd,zoom,";
    if (message.starts_with(zoomPrefix))
    {
        const std::string_view payload =
            message.substr(zoomPrefix.size());
        const size_t firstComma = payload.find(',');
        const size_t secondComma =
            firstComma == std::string_view::npos
                ? std::string_view::npos
                : payload.find(',', firstComma + 1);

        int steps = 0;
        double x = 0.5;
        double y = 0.5;
        if (firstComma != std::string_view::npos &&
            secondComma != std::string_view::npos &&
            ParseInt(payload.substr(0, firstComma), steps) &&
            ParseDouble(
                payload.substr(
                    firstComma + 1,
                    secondComma - firstComma - 1),
                x) &&
            ParseDouble(payload.substr(secondComma + 1), y))
        {
            SendCtrlWheelZoom(
                steps,
                std::clamp(x, 0.0, 1.0),
                std::clamp(y, 0.0, 1.0));
        }
        return true;
    }

    constexpr std::string_view colorPrefix =
        "cmd,whiteboard,color,";
    if (message.starts_with(colorPrefix))
    {
        const std::string_view payload =
            message.substr(colorPrefix.size());
        const size_t firstComma = payload.find(',');
        const size_t secondComma =
            firstComma == std::string_view::npos
                ? std::string_view::npos
                : payload.find(',', firstComma + 1);

        int red = 255;
        int green = 70;
        int blue = 60;
        if (firstComma != std::string_view::npos &&
            secondComma != std::string_view::npos &&
            ParseInt(payload.substr(0, firstComma), red) &&
            ParseInt(
                payload.substr(
                    firstComma + 1,
                    secondComma - firstComma - 1),
                green) &&
            ParseInt(payload.substr(secondComma + 1), blue))
        {
            gWhiteboardBrushColor.store(
                RGB(
                    std::clamp(red, 0, 255),
                    std::clamp(green, 0, 255),
                    std::clamp(blue, 0, 255)),
                std::memory_order_relaxed);
        }
        return true;
    }

    constexpr std::string_view sizePrefix =
        "cmd,whiteboard,size,";
    if (message.starts_with(sizePrefix))
    {
        int size = 7;
        if (ParseInt(message.substr(sizePrefix.size()), size))
        {
            gWhiteboardBrushSize.store(
                std::clamp(size, 1, 32),
                std::memory_order_relaxed);
        }
        return true;
    }

    if (message == "cmd,release")
    {
        ReleaseActiveInputState();
        return true;
    }
    if (message == "cmd,undo")
    {
        SendKeyboardShortcut('Z');
        PostStatus(L"Undo");
        return true;
    }

    if (message == "cmd,redo")
    {
        SendKeyboardShortcut('Y');
        PostStatus(L"Redo");
        return true;
    }

    if (message == "cmd,whiteboard,on")
    {
        SetWhiteboardActive(true);
        return true;
    }
    if (message == "cmd,whiteboard,off")
    {
        SetWhiteboardActive(false);
        return true;
    }
    if (message == "cmd,whiteboard,toggle")
    {
        SetWhiteboardActive(
            !gWhiteboardActive.load(std::memory_order_relaxed));
        return true;
    }
    if (message == "cmd,whiteboard,clear")
    {
        ClearWhiteboardInk();
        return true;
    }
    if (message == "cmd,whiteboard,clip")
    {
        PostMessageW(gMainWindow, WM_APP_CLIP_WHITEBOARD, 0, 0);
        return true;
    }

    return false;
}

bool SendMouseButton(DWORD flags)
{
    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dwFlags = flags;
    if (SendInput(1, &input, sizeof(input)) != 1)
    {
        PostStatus(L"Mouse injection failed (check target elevation).");
        return false;
    }
    return true;
}

void InjectTouchMouse(const InputEvent& event, POINT point, HWND target)
{
    std::lock_guard lock(gInputMutex);

    if (event.phase == 'd')
    {
        if (gTouchDown)
        {
            return;
        }
        if (!gScreenRectActive.load(std::memory_order_relaxed))
        {
            ActivateTargetWindow(target);
            if (!PointBelongsToTarget(point, target))
            {
                PostStatus(L"Input blocked: selected target is not visible at the mapped touch position.");
                return;
            }
        }

        if (!SetCursorPos(point.x, point.y) || !SendMouseButton(MOUSEEVENTF_LEFTDOWN)) return;
        gTouchDown = true;
        gActiveTouchPointer = event.pointerId;
    }
    else if (event.phase == 'm')
    {
        if (!gTouchDown || event.pointerId != gActiveTouchPointer)
        {
            return;
        }
        SetCursorPos(point.x, point.y);
    }
    else if (event.phase == 'u' || event.phase == 'c')
    {
        if (!gTouchDown || event.pointerId != gActiveTouchPointer)
        {
            return;
        }
        SetCursorPos(point.x, point.y);
        SendMouseButton(MOUSEEVENTF_LEFTUP);
        gTouchDown = false;
        gActiveTouchPointer = -1;
    }
}

GestureTouchState* FindGestureTouch(int id)
{
    for (GestureTouchState& touch : gGestureTouches)
    {
        if (touch.active && touch.id == id)
        {
            return &touch;
        }
    }
    return nullptr;
}

GestureTouchState* AllocateGestureTouch(int id)
{
    if (GestureTouchState* existing = FindGestureTouch(id))
    {
        return existing;
    }

    bool hasActiveTouch = false;
    for (const GestureTouchState& touch : gGestureTouches)
    {
        if (touch.active)
        {
            hasActiveTouch = true;
            break;
        }
    }

    for (size_t index = 0; index < gGestureTouches.size(); ++index)
    {
        GestureTouchState& touch = gGestureTouches[index];
        if (!touch.active)
        {
            touch.id = id;
            touch.injectedId = static_cast<UINT32>(index + 1);
            touch.active = true;
            touch.primary = !hasActiveTouch;
            return &touch;
        }
    }
    return nullptr;
}

void ClearGestureTouches()
{
    for (GestureTouchState& touch : gGestureTouches)
    {
        touch = {};
        touch.id = -1;
    }
}

void FillTouchInfo(
    POINTER_TOUCH_INFO& info,
    const GestureTouchState& touch,
    POINTER_FLAGS flags)
{
    ZeroMemory(&info, sizeof(info));
    info.pointerInfo.pointerType = PT_TOUCH;
    info.pointerInfo.pointerId = touch.injectedId;
    info.pointerInfo.pointerFlags =
        touch.primary
            ? static_cast<POINTER_FLAGS>(flags | POINTER_FLAG_PRIMARY)
            : flags;
    info.pointerInfo.ptPixelLocation = touch.point;
    info.touchFlags = TOUCH_FLAG_NONE;
    info.touchMask = static_cast<TOUCH_MASK>(
        TOUCH_MASK_CONTACTAREA |
        TOUCH_MASK_ORIENTATION |
        TOUCH_MASK_PRESSURE);
    info.rcContact.left = touch.point.x - 4;
    info.rcContact.top = touch.point.y - 4;
    info.rcContact.right = touch.point.x + 4;
    info.rcContact.bottom = touch.point.y + 4;
    info.orientation = 90;
    info.pressure = 512;
}

void ReleaseGestureTouches()
{
    if (!gTouchInjectionReady)
    {
        ClearGestureTouches();
        return;
    }

    std::array<POINTER_TOUCH_INFO, 4> infos{};
    UINT32 count = 0;

    for (const GestureTouchState& touch : gGestureTouches)
    {
        if (!touch.active)
        {
            continue;
        }

        FillTouchInfo(
            infos[count++],
            touch,
            POINTER_FLAG_UP);
    }

    if (count > 0 &&
        !InjectTouchInput(count, infos.data()))
    {
        const DWORD error = GetLastError();
        PostStatus(
            L"Synthetic touch release failed. GetLastError=" +
            std::to_wstring(error));
    }

    ClearGestureTouches();
}

void InjectGestureTouch(const InputEvent& event, POINT point, HWND target)
{
    if (!gTouchInjectionReady)
    {
        return;
    }

    std::lock_guard lock(gInputMutex);

    if (event.phase == 'd' &&
        !gScreenRectActive.load(std::memory_order_relaxed))
    {
        ActivateTargetWindow(target);
        if (!PointBelongsToTarget(point, target)) return;
    }

    GestureTouchState* changed = nullptr;
    if (event.phase == 'd')
    {
        changed = AllocateGestureTouch(event.pointerId);
        if (!changed)
        {
            return;
        }
        changed->point = point;
    }
    else
    {
        changed = FindGestureTouch(event.pointerId);
        if (!changed)
        {
            return;
        }
        changed->point = point;
    }

    std::array<POINTER_TOUCH_INFO, 4> infos{};
    UINT32 count = 0;

    for (const GestureTouchState& touch : gGestureTouches)
    {
        if (!touch.active)
        {
            continue;
        }

        POINTER_FLAGS flags =
            POINTER_FLAG_UPDATE |
            POINTER_FLAG_INRANGE |
            POINTER_FLAG_INCONTACT;

        if (touch.id == event.pointerId)
        {
            if (event.phase == 'd')
            {
                flags =
                    POINTER_FLAG_DOWN |
                    POINTER_FLAG_INRANGE |
                    POINTER_FLAG_INCONTACT;
            }
            else if (event.phase == 'u' || event.phase == 'c')
            {
                flags = POINTER_FLAG_UP;
            }
        }

        FillTouchInfo(infos[count++], touch, flags);
    }

    if (count > 0 &&
        !InjectTouchInput(count, infos.data()))
    {
        const DWORD error = GetLastError();
        PostStatus(
            L"Synthetic touch gesture failed. GetLastError=" +
            std::to_wstring(error));
    }

    if (event.phase == 'u' || event.phase == 'c')
    {
        changed->active = false;
        changed->id = -1;
    }
}

void DrawWhiteboardInput(const InputEvent& event)
{
    if (!gWhiteboardActive.load(std::memory_order_relaxed))
    {
        return;
    }

    std::lock_guard lock(gWhiteboardMutex);
    if (gWhiteboardSegments.size() >= kMaxWhiteboardSegments)
    {
        if (event.phase == 'd') PostStatus(L"Whiteboard history is full; clip or clear the ink.");
        gWhiteboardStrokeActive = false;
        return;
    }

    const int baseSize =
        gWhiteboardBrushSize.load(std::memory_order_relaxed);
    const int width =
        std::clamp(
            static_cast<int>(std::lround(
                static_cast<double>(baseSize) *
                (0.65 + event.pressure * 0.7))),
            1,
            48);
    const COLORREF color =
        gWhiteboardBrushColor.load(std::memory_order_relaxed);

    if (event.phase == 'd')
    {
        gWhiteboardStrokeActive = true;
        gWhiteboardLastX = event.x;
        gWhiteboardLastY = event.y;

        // Keep very short Pencil taps/strokes visible.
        gWhiteboardSegments.push_back({
            event.x,
            event.y,
            event.x,
            event.y,
            width,
            color});
    }
    else if (event.phase == 'm' && gWhiteboardStrokeActive)
    {
        gWhiteboardSegments.push_back({
            gWhiteboardLastX,
            gWhiteboardLastY,
            event.x,
            event.y,
            width,
            color});

        gWhiteboardLastX = event.x;
        gWhiteboardLastY = event.y;
    }
    else if ((event.phase == 'u' || event.phase == 'c') &&
             gWhiteboardStrokeActive)
    {
        if (event.phase == 'u' &&
            (event.x != gWhiteboardLastX ||
             event.y != gWhiteboardLastY))
        {
            gWhiteboardSegments.push_back({
                gWhiteboardLastX,
                gWhiteboardLastY,
                event.x,
                event.y,
                width,
            color});
        }

        gWhiteboardStrokeActive = false;
    }

    // The UI timer presents new segments asynchronously; never repaint under the lock.
}

void ProcessInputMessage(const std::string& message)
{
    std::lock_guard lock(gInputMutex);
    if (ProcessCommandMessage(message))
    {
        return;
    }

    InputEvent event;
    if (!ParseInputEvent(message, event))
    {
        return;
    }

    if (gWhiteboardActive.load(std::memory_order_relaxed) &&
        event.device == 'p')
    {
        DrawWhiteboardInput(event);
        return;
    }

    if (gWhiteboardActive.load(std::memory_order_relaxed) &&
        event.device == 'g')
    {
        return;
    }

    POINT point{};
    HWND target = nullptr;

    if (event.device == 'p')
    {
        if (!MapPenToTarget(event, point, target))
        {
            ReleaseActiveInputState();
            return;
        }
        InjectPen(event, point, target);
    }
    else if (event.device == 't')
    {
        if (!MapToTarget(event.x, event.y, point, target))
        {
            ReleaseActiveInputState();
            return;
        }
        InjectTouchMouse(event, point, target);
    }
    else if (event.device == 'g')
    {
        if (!MapToTarget(event.x, event.y, point, target))
        {
            ReleaseActiveInputState();
            return;
        }
        InjectGestureTouch(event, point, target);
    }
}

void ReleaseActiveInputState()
{
    std::lock_guard lock(gInputMutex);

    if (gTouchDown)
    {
        SendMouseButton(MOUSEEVENTF_LEFTUP);
        gTouchDown = false;
        gActiveTouchPointer = -1;
    }

    ReleaseGestureTouches();

    if (gPenInRange && gPenDevice)
    {
        if (gPenDown) InjectPenPacket(
            gLastPenScreenPoint,
            POINTER_FLAG_UP | POINTER_FLAG_INRANGE,
            0,
            gLastPenTiltX,
            gLastPenTiltY);
        InjectPenPacket(
            gLastPenScreenPoint,
            POINTER_FLAG_UP,
            0,
            gLastPenTiltX,
            gLastPenTiltY);
    }

    gPenDown = false;
    gPenInRange = false;
    gPenTargetGeometry.valid = false;
    {
        std::lock_guard inkLock(gWhiteboardMutex);
        gWhiteboardStrokeActive = false;
    }
}

void WebSocketLoop(SOCKET socket)
{
    {
        std::lock_guard lock(gSessionMutex);
        const SOCKET previous = gWebSocketClient.load();
        if (previous != INVALID_SOCKET && previous != socket) shutdown(previous, SD_BOTH);
        {
            std::lock_guard sendLock(gWebSocketSendMutex);
            ++gSessionGeneration;
            gWebSocketClient.store(socket);
        }
        ReleaseActiveInputState();
    }
    PostStatus(L"Browser connected. Input is live.");
    SendWhiteboardStateToBrowser();

    std::string message;
    uint8_t messageOpcode = 0;
    int64_t lastDispatchUs = 0;
    constexpr size_t kTextLimit = 4096;
    constexpr size_t kImageLimit = 32u * 1024u * 1024u;
    while (gRunning.load() && gWebSocketClient.load() == socket)
    {
        uint8_t header[2]{};
        if (!RecvExact(socket, header, 2)) break;
        const bool final = (header[0] & 0x80) != 0;
        const uint8_t opcode = header[0] & 0x0f;
        const bool control = opcode >= 8;
        if ((header[0] & 0x70) || !(header[1] & 0x80) ||
            (opcode != 0 && opcode != 1 && opcode != 2 && opcode != 8 && opcode != 9 && opcode != 10))
            break;
        uint64_t length = header[1] & 0x7f;
        if (control && (!final || length > 125)) break;
        if (length == 126)
        {
            uint8_t extended[2]{};
            if (!RecvExact(socket, extended, 2)) break;
            length = (static_cast<uint64_t>(extended[0]) << 8) | extended[1];
            if (length < 126) break;
        }
        else if (length == 127)
        {
            uint8_t extended[8]{};
            if (!RecvExact(socket, extended, 8) || (extended[0] & 0x80)) break;
            length = 0;
            for (uint8_t byte : extended) length = (length << 8) | byte;
            if (length < 65536) break;
        }
        if (!control)
        {
            if (opcode == 0 && messageOpcode == 0) break;
            if (opcode != 0 && messageOpcode != 0) break;
            if (opcode != 0) messageOpcode = opcode;
            const size_t limit = messageOpcode == 1 ? kTextLimit : kImageLimit;
            if (length > limit || message.size() > limit - static_cast<size_t>(length)) break;
        }
        uint8_t mask[4]{};
        if (!RecvExact(socket, mask, 4)) break;
        std::string payload(static_cast<size_t>(length), '\0');
        if (!payload.empty() && !RecvExact(socket, reinterpret_cast<uint8_t*>(payload.data()), payload.size())) break;
        for (size_t i = 0; i < payload.size(); ++i)
            payload[i] = static_cast<char>(static_cast<uint8_t>(payload[i]) ^ mask[i % 4]);

        if (control)
        {
            if (opcode == 8 || opcode == 9)
            {
                if (opcode == 8 && payload.size() == 1) break;
                std::lock_guard sendLock(gWebSocketSendMutex);
                if (!SendWebSocketFrame(socket, opcode == 8 ? 8 : 10, payload) || opcode == 8) break;
            }
            continue;
        }
        message += payload;
        if (!final) continue;
        {
            std::lock_guard sessionLock(gSessionMutex);
            if (!gRunning.load() || gWebSocketClient.load() != socket) break;
            if (messageOpcode == 1)
            {
                if (message.starts_with("ping,"))
                {
                    std::lock_guard sendLock(gWebSocketSendMutex);
                    if (!SendWebSocketFrame(socket, 1, "pong," + message.substr(5) + "," + std::to_string(lastDispatchUs))) break;
                }
                else
                {
                    const auto started = std::chrono::steady_clock::now();
                    ProcessInputMessage(message);
                    lastDispatchUs = std::chrono::duration_cast<std::chrono::microseconds>(
                        std::chrono::steady_clock::now() - started).count();
                }
            }
            else
            {
                const bool ok = PutPngOnClipboard(reinterpret_cast<const uint8_t*>(message.data()), message.size());
                PostStatus(ok ? L"Marked-up image copied to Windows clipboard." : L"Could not decode marked-up image.");
            }
        }
        message.clear();
        messageOpcode = 0;
    }
    {
        std::lock_guard lock(gSessionMutex);
        if (gWebSocketClient.load() == socket)
        {
            {
                std::lock_guard sendLock(gWebSocketSendMutex);
                ++gSessionGeneration;
                gWebSocketClient.store(INVALID_SOCKET);
            }
            ReleaseActiveInputState();
            PostStatus(L"Client disconnected. Waiting for browser...");
        }
    }
}

bool ReadHttpRequest(SOCKET socket, std::string& request)
{
    request.clear();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    std::array<char, 2048> buffer{};

    while (request.find("\r\n\r\n") == std::string::npos)
    {
        if (std::chrono::steady_clock::now() >= deadline) return false;
        const int received =
            RecvSome(
                socket,
                buffer.data(),
                static_cast<int>(buffer.size()));
        if (received <= 0)
        {
            return false;
        }

        request.append(buffer.data(), static_cast<size_t>(received));
        if (request.size() > 16 * 1024)
        {
            return false;
        }
    }

    return true;
}

void SendHttp(SOCKET socket, std::string_view status, std::string_view contentType, std::string_view body)
{
    std::ostringstream headers;
    headers << "HTTP/1.1 " << status << "\r\n"
            << "Content-Type: " << contentType << "\r\n"
            << "Content-Length: " << body.size() << "\r\n"
            << "Cache-Control: no-store\r\n"
            << "Connection: close\r\n\r\n";

    const std::string headerText = headers.str();
    SendAll(socket, headerText);
    SendAll(socket, body.data(), body.size());
}

void HandleClient(SOCKET socket)
{
    std::string request;
    if (!ReadHttpRequest(socket, request))
    {
        UnregisterOpenClientSocket(socket);
        closesocket(socket);
        return;
    }

    std::istringstream firstLineStream(request);
    std::string method;
    std::string path;
    std::string version;
    firstLineStream >> method >> path >> version;

    const std::string upgrade = ToLower(GetHeaderValue(request, "Upgrade"));
    if (method == "GET" && path == "/ws" && upgrade == "websocket")
    {
        const std::string key = GetHeaderValue(request, "Sec-WebSocket-Key");
        DWORD keyBytes = 0;
        const bool validKey = CryptStringToBinaryA(key.c_str(), static_cast<DWORD>(key.size()),
            CRYPT_STRING_BASE64 | CRYPT_STRING_STRICT, nullptr, &keyBytes, nullptr, nullptr) && keyBytes == 16;
        const std::string accept = validKey && version == "HTTP/1.1" &&
            GetHeaderValue(request, "Sec-WebSocket-Version") == "13" &&
            ToLower(GetHeaderValue(request, "Connection")).find("upgrade") != std::string::npos
            ? MakeWebSocketAccept(key) : std::string{};
        if (accept.empty())
        {
            SendHttp(socket, "400 Bad Request", "text/plain; charset=utf-8", "Bad WebSocket handshake");
        }
        else
        {
            std::ostringstream response;
            response << "HTTP/1.1 101 Switching Protocols\r\n"
                     << "Upgrade: websocket\r\n"
                     << "Connection: Upgrade\r\n"
                     << "Sec-WebSocket-Accept: " << accept << "\r\n\r\n";
            if (SendAll(socket, response.str()))
            {
                const DWORD idleTimeout = 20000;
                setsockopt(socket, SOL_SOCKET, SO_RCVTIMEO,
                    reinterpret_cast<const char*>(&idleTimeout), sizeof(idleTimeout));
                WebSocketLoop(socket);
            }
        }
    }
    else if (method == "GET" && (path == "/" || path == "/index.html"))
    {
        SendHttp(socket, "200 OK", "text/html; charset=utf-8", kWebUi);
    }
    else if (method == "GET" && path == "/health")
    {
        SendHttp(socket, "200 OK", "text/plain; charset=utf-8", "ok");
    }
    else
    {
        SendHttp(socket, "404 Not Found", "text/plain; charset=utf-8", "Not found");
    }

    shutdown(socket, SD_BOTH);
    std::lock_guard lock(gWebSocketSendMutex);
    UnregisterOpenClientSocket(socket);
    closesocket(socket);
}

void ServerMain()
{
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
    {
        gServerFailed.store(true);
        PostStatus(L"Winsock startup failed.");
        return;
    }
    SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener == INVALID_SOCKET)
    {
        gServerFailed.store(true);
        PostStatus(L"Could not create listening socket.");
        WSACleanup();
        return;
    }
    BOOL exclusive = TRUE;
    setsockopt(listener, SOL_SOCKET, SO_EXCLUSIVEADDRUSE,
        reinterpret_cast<const char*>(&exclusive), sizeof(exclusive));
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(kPort);
    if (bind(listener, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == SOCKET_ERROR ||
        listen(listener, 8) == SOCKET_ERROR)
    {
        gServerFailed.store(true);
        PostStatus(L"Could not listen on HTTP port 8765.");
        closesocket(listener);
        WSACleanup();
        return;
    }
    gListenSocket.store(listener);
    if (!gRunning.load())
    {
        const SOCKET current = gListenSocket.exchange(INVALID_SOCKET);
        if (current != INVALID_SOCKET) closesocket(current);
        WSACleanup();
        return;
    }
    const std::string ip = GetLocalIPv4();
    PostStatus(L"Ready: http://" + std::wstring(ip.begin(), ip.end()) + L":8765 (trusted LAN only)");
    struct ClientWorker
    {
        std::thread thread;
        std::shared_ptr<std::atomic<bool>> done;
    };
    std::vector<ClientWorker> workers;
    workers.reserve(8);
    while (gRunning.load())
    {
        SOCKET client = accept(listener, nullptr, nullptr);
        if (client == INVALID_SOCKET) break;
        for (auto it = workers.begin(); it != workers.end();)
        {
            if (it->done->load())
            {
                it->thread.join();
                it = workers.erase(it);
            }
            else ++it;
        }
        if (!gRunning.load() || workers.size() >= 8)
        {
            closesocket(client);
            continue;
        }
        BOOL noDelay = TRUE;
        DWORD readTimeout = 5000, writeTimeout = 2000;
        setsockopt(client, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&noDelay), sizeof(noDelay));
        setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&readTimeout), sizeof(readTimeout));
        setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&writeTimeout), sizeof(writeTimeout));
        RegisterOpenClientSocket(client);
        auto done = std::make_shared<std::atomic<bool>>(false);
        try
        {
            workers.push_back({std::thread([client, done] {
                try
                {
                    HandleClient(client);
                }
                catch (...)
                {
                    {
                        std::lock_guard sessionLock(gSessionMutex);
                        if (gWebSocketClient.load() == client)
                        {
                            shutdown(client, SD_BOTH);
                            std::lock_guard sendLock(gWebSocketSendMutex);
                            ++gSessionGeneration;
                            gWebSocketClient.store(INVALID_SOCKET);
                            ReleaseActiveInputState();
                        }
                    }
                    shutdown(client, SD_BOTH);
                    std::lock_guard sendLock(gWebSocketSendMutex);
                    UnregisterOpenClientSocket(client);
                    closesocket(client);
                    PostStatus(L"Client session aborted after an internal error.");
                }
                done->store(true);
            }), done});
        }
        catch (...)
        {
            UnregisterOpenClientSocket(client);
            closesocket(client);
        }
    }
    if (gRunning.load()) gServerFailed.store(true);
    ShutdownOpenClientSockets();
    for (auto& worker : workers) worker.thread.join();
    const SOCKET current = gListenSocket.exchange(INVALID_SOCKET);
    if (current != INVALID_SOCKET) closesocket(current);
    WSACleanup();
}

void DrawWhiteboardSegment(HDC dc, const WhiteboardSegment& segment, int width, int height)
{
    const int x1 = static_cast<int>(std::lround(segment.x1 * (width - 1)));
    const int y1 = static_cast<int>(std::lround(segment.y1 * (height - 1)));
    const int x2 = static_cast<int>(std::lround(segment.x2 * (width - 1)));
    const int y2 = static_cast<int>(std::lround(segment.y2 * (height - 1)));
    HPEN pen = CreatePen(PS_SOLID, segment.width, segment.color);
    if (!pen) return;
    HGDIOBJ oldPen = SelectObject(dc, pen);
    if (x1 == x2 && y1 == y2)
    {
        HBRUSH brush = CreateSolidBrush(segment.color);
        if (brush)
        {
            HGDIOBJ oldBrush = SelectObject(dc, brush);
            Ellipse(dc, x1 - segment.width / 2, y1 - segment.width / 2,
                x1 + segment.width / 2 + 1, y1 + segment.width / 2 + 1);
            SelectObject(dc, oldBrush);
            DeleteObject(brush);
        }
    }
    else
    {
        MoveToEx(dc, x1, y1, nullptr);
        LineTo(dc, x2, y2);
    }
    SelectObject(dc, oldPen);
    DeleteObject(pen);
}

struct WhiteboardSurface
{
    HDC dc = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ original = nullptr;
    int width = 0, height = 0;
    size_t drawn = 0, generation = 0;

    void Reset()
    {
        if (dc && original) SelectObject(dc, original);
        if (bitmap) DeleteObject(bitmap);
        if (dc) DeleteDC(dc);
        dc = nullptr; bitmap = nullptr; original = nullptr;
        width = height = 0;
        drawn = 0;
    }

    bool Ensure(HDC reference, int w, int h)
    {
        if (dc && width == w && height == h) return true;
        Reset();
        dc = CreateCompatibleDC(reference);
        bitmap = CreateCompatibleBitmap(reference, w, h);
        if (!dc || !bitmap)
        {
            Reset();
            return false;
        }
        original = SelectObject(dc, bitmap);
        if (!original || original == HGDI_ERROR)
        {
            original = nullptr;
            Reset();
            return false;
        }
        width = w; height = h;
        Clear();
        return true;
    }

    void Clear()
    {
        RECT rect{0, 0, width, height};
        HBRUSH background = CreateSolidBrush(RGB(1, 2, 3));
        if (background)
        {
            FillRect(dc, &rect, background);
            DeleteObject(background);
        }
        drawn = 0;
    }

    bool Dirty()
    {
        std::lock_guard lock(gWhiteboardMutex);
        return !dc || generation != gWhiteboardClearGeneration || drawn != gWhiteboardSegments.size();
    }

    void Update()
    {
        std::vector<WhiteboardSegment> pending;
        bool clear = false;
        {
            std::lock_guard lock(gWhiteboardMutex);
            if (generation != gWhiteboardClearGeneration || drawn > gWhiteboardSegments.size())
            {
                generation = gWhiteboardClearGeneration;
                drawn = 0;
                clear = true;
            }
            pending.assign(gWhiteboardSegments.begin() + static_cast<std::ptrdiff_t>(drawn),
                gWhiteboardSegments.end());
        }
        if (clear) Clear();
        for (const auto& segment : pending) DrawWhiteboardSegment(dc, segment, width, height);
        drawn += pending.size();
    }
};

WhiteboardSurface gInkSurface;

LRESULT CALLBACK WhiteboardProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT:
    {
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(hwnd, &paint);
        RECT rect{};
        GetClientRect(hwnd, &rect);
        const int width = std::max(1L, rect.right - rect.left);
        const int height = std::max(1L, rect.bottom - rect.top);
        if (gInkSurface.Ensure(dc, width, height))
        {
            gInkSurface.Update();
            BitBlt(dc, 0, 0, width, height, gInkSurface.dc, 0, 0, SRCCOPY);
        }
        else
        {
            HBRUSH background = CreateSolidBrush(RGB(1, 2, 3));
            if (background) { FillRect(dc, &rect, background); DeleteObject(background); }
        }
        HPEN modePen = CreatePen(PS_SOLID, 2, RGB(255, 65, 180));
        HGDIOBJ oldPen = SelectObject(dc, modePen);
        HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(HOLLOW_BRUSH));
        Rectangle(dc, 1, 1, std::max(2L, rect.right - 1), std::max(2L, rect.bottom - 1));
        SelectObject(dc, oldBrush);
        SelectObject(dc, oldPen);
        DeleteObject(modePen);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 65, 180));
        TextOutW(dc, 10, 8, L"WHITEBOARD", 10);
        EndPaint(hwnd, &paint);
        return 0;
    }
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

void DestroyWhiteboardOverlay()
{
    gInkSurface.Reset();
    if (gWhiteboardWindow)
    {
        HWND window = gWhiteboardWindow;
        gWhiteboardWindow = nullptr;
        DestroyWindow(window);
    }
}

void UpdateWhiteboardOverlay()
{
    if (!gWhiteboardActive.load(std::memory_order_relaxed))
    {
        if (gWhiteboardWindow)
        {
            ShowWindow(gWhiteboardWindow, SW_HIDE);
        }
        return;
    }

    RECT mapping{};
    if (!GetCurrentMappingRect(mapping))
    {
        if (gWhiteboardWindow)
        {
            ShowWindow(gWhiteboardWindow, SW_HIDE);
        }
        return;
    }

    if (!gWhiteboardWindow)
    {
        gWhiteboardWindow = CreateWindowExW(
            WS_EX_LAYERED |
                WS_EX_TRANSPARENT |
                WS_EX_TOOLWINDOW |
                WS_EX_NOACTIVATE |
                WS_EX_TOPMOST,
            kWhiteboardClassName,
            L"",
            WS_POPUP,
            mapping.left,
            mapping.top,
            mapping.right - mapping.left,
            mapping.bottom - mapping.top,
            nullptr,
            nullptr,
            gInstance,
            nullptr);

        if (!gWhiteboardWindow)
        {
            PostStatus(L"Could not create whiteboard overlay.");
            return;
        }

        SetLayeredWindowAttributes(
            gWhiteboardWindow,
            RGB(1, 2, 3),
            255,
            LWA_COLORKEY);
    }

    RECT current{};
    GetWindowRect(gWhiteboardWindow, &current);
    if (IsWindowVisible(gWhiteboardWindow) && EqualRect(&current, &mapping)) return;
    SetWindowPos(
        gWhiteboardWindow,
        HWND_TOPMOST,
        mapping.left,
        mapping.top,
        std::max(1L, mapping.right - mapping.left),
        std::max(1L, mapping.bottom - mapping.top),
        SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(gWhiteboardWindow, nullptr, FALSE);
}

void SetWhiteboardActive(bool active)
{
    {
        std::lock_guard lock(gInputMutex);
        ReleaseActiveInputState();
        gWhiteboardActive.store(active, std::memory_order_release);
    }
    if (GetCurrentThreadId() != gUiThreadId)
    {
        PostMessageW(gMainWindow, WM_APP_WHITEBOARD, 0, 0);
        SendWhiteboardStateToBrowser();
        return;
    }

    if (gWhiteboardToggle)
    {
        SendMessageW(
            gWhiteboardToggle,
            BM_SETCHECK,
            active ? BST_CHECKED : BST_UNCHECKED,
            0);
    }

    SendWhiteboardStateToBrowser();

    if (active)
    {
        UpdateWhiteboardOverlay();
        PostStatus(
            L"Whiteboard enabled. Pencil/finger-draw now inks the transparent overlay.");
    }
    else
    {
        if (gWhiteboardWindow)
        {
            ShowWindow(gWhiteboardWindow, SW_HIDE);
        }
        PostStatus(L"Whiteboard disabled.");
    }
}

void ClearWhiteboardInk()
{
    {
        std::lock_guard lock(gWhiteboardMutex);
        gWhiteboardSegments.clear();
        ++gWhiteboardClearGeneration;
        gWhiteboardStrokeActive = false;
    }

    PostMessageW(gMainWindow, WM_APP_WHITEBOARD, 0, 0);
    PostStatus(L"Whiteboard ink cleared.");
}

HBITMAP CaptureMappingBitmap(const RECT& mapping)
{
    const int width = mapping.right - mapping.left;
    const int height = mapping.bottom - mapping.top;
    if (width <= 0 || height <= 0)
    {
        return nullptr;
    }

    HDC screenDc = GetDC(nullptr);
    if (!screenDc)
    {
        return nullptr;
    }

    HDC memoryDc = CreateCompatibleDC(screenDc);
    HBITMAP bitmap =
        CreateCompatibleBitmap(screenDc, width, height);

    if (!memoryDc || !bitmap)
    {
        if (bitmap) DeleteObject(bitmap);
        if (memoryDc) DeleteDC(memoryDc);
        ReleaseDC(nullptr, screenDc);
        return nullptr;
    }

    HGDIOBJ oldBitmap = SelectObject(memoryDc, bitmap);
    const BOOL copied = BitBlt(
        memoryDc,
        0,
        0,
        width,
        height,
        screenDc,
        mapping.left,
        mapping.top,
        SRCCOPY);

    if (copied)
    {
        std::vector<WhiteboardSegment> segments;
        {
            std::lock_guard lock(gWhiteboardMutex);
            segments = gWhiteboardSegments;
        }
        for (const auto& segment : segments) DrawWhiteboardSegment(memoryDc, segment, width, height);
    }

    SelectObject(memoryDc, oldBitmap);
    DeleteDC(memoryDc);
    ReleaseDC(nullptr, screenDc);

    if (!copied)
    {
        DeleteObject(bitmap);
        return nullptr;
    }

    return bitmap;
}

void ClipWhiteboardToClipboard()
{
    RECT mapping{};
    if (!GetCurrentMappingRect(mapping))
    {
        PostStatus(L"Whiteboard clip failed: no valid mapping area.");
        return;
    }

    const bool wasVisible =
        gWhiteboardWindow &&
        IsWindowVisible(gWhiteboardWindow);
    if (wasVisible)
    {
        ShowWindow(gWhiteboardWindow, SW_HIDE);
        DwmFlush();
    }

    HBITMAP bitmap = CaptureMappingBitmap(mapping);

    if (wasVisible)
    {
        UpdateWhiteboardOverlay();
    }

    if (!bitmap)
    {
        PostStatus(L"Whiteboard clip failed: could not capture the screen.");
        return;
    }

    std::vector<uint8_t> png;
    const bool encoded = EncodeBitmapToPng(bitmap, png);
    DeleteObject(bitmap);

    if (!encoded ||
        !PutPngOnClipboard(png.data(), png.size()))
    {
        PostStatus(L"Whiteboard clip failed: could not write the clipboard.");
        return;
    }

    PostStatus(
        L"Whiteboard clip copied to clipboard (" +
        std::to_wstring(png.size() / 1024) +
        L" KB).");
}

void DestroyZoneSelector()
{
    if (gZoneSelectWindow)
    {
        HWND window = gZoneSelectWindow;
        gZoneSelectWindow = nullptr;
        DestroyWindow(window);
    }
    gZoneDragging = false;
}

void SetZoneStatusText()
{
    if (!gZoneText)
    {
        return;
    }

    if (gScreenRectActive.load(std::memory_order_relaxed))
    {
        const int left =
            gScreenRectLeft.load(std::memory_order_relaxed);
        const int top =
            gScreenRectTop.load(std::memory_order_relaxed);
        const int width =
            gScreenRectWidth.load(std::memory_order_relaxed);
        const int height =
            gScreenRectHeight.load(std::memory_order_relaxed);

        const std::wstring text =
            L"Screen rect: " +
            std::to_wstring(width) + L"x" +
            std::to_wstring(height) + L" @ " +
            std::to_wstring(left) + L"," +
            std::to_wstring(top);
        SetWindowTextW(gZoneText, text.c_str());
        return;
    }

    if (!gZoneActive.load(std::memory_order_relaxed))
    {
        SetWindowTextW(gZoneText, L"Mapping: full selected window");
        return;
    }

    const int left = static_cast<int>(std::lround(gZoneX.load(std::memory_order_relaxed) * 100.0));
    const int top = static_cast<int>(std::lround(gZoneY.load(std::memory_order_relaxed) * 100.0));
    const int width = static_cast<int>(std::lround(gZoneWidth.load(std::memory_order_relaxed) * 100.0));
    const int height = static_cast<int>(std::lround(gZoneHeight.load(std::memory_order_relaxed) * 100.0));

    const std::wstring text =
        L"Zone: " + std::to_wstring(width) + L"% x " + std::to_wstring(height) +
        L"%  @ " + std::to_wstring(left) + L"%, " + std::to_wstring(top) + L"%";
    SetWindowTextW(gZoneText, text.c_str());
}

void DestroyZoneOutline()
{
    if (gZoneOutlineWindow)
    {
        HWND window = gZoneOutlineWindow;
        gZoneOutlineWindow = nullptr;
        gZoneOutlineOwner = nullptr;
        DestroyWindow(window);
    }
}

void ClearZone()
{
    std::lock_guard lock(gInputMutex);
    ReleaseActiveInputState();
    gScreenRectActive.store(false, std::memory_order_relaxed);
    gScreenRectLeft.store(0, std::memory_order_relaxed);
    gScreenRectTop.store(0, std::memory_order_relaxed);
    gScreenRectWidth.store(1, std::memory_order_relaxed);
    gScreenRectHeight.store(1, std::memory_order_relaxed);
    gSelectingScreenRect = false;

    gZoneActive.store(false, std::memory_order_relaxed);
    gZoneTarget.store(nullptr, std::memory_order_relaxed);
    gZoneX.store(0.0, std::memory_order_relaxed);
    gZoneY.store(0.0, std::memory_order_relaxed);
    gZoneWidth.store(1.0, std::memory_order_relaxed);
    gZoneHeight.store(1.0, std::memory_order_relaxed);
    gPenTargetGeometry.valid = false;
    DestroyZoneSelector();
    DestroyZoneOutline();
    SetZoneStatusText();
}

LRESULT CALLBACK ZoneOutlineProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_NCHITTEST:
        return HTTRANSPARENT;

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT:
    {
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(hwnd, &paint);
        RECT rect{};
        GetClientRect(hwnd, &rect);

        const COLORREF keyColor = RGB(1, 2, 3);
        HBRUSH background = CreateSolidBrush(keyColor);
        FillRect(dc, &rect, background);
        DeleteObject(background);

        HPEN pen = CreatePen(PS_SOLID, 3, RGB(0, 220, 255));
        HGDIOBJ oldPen = SelectObject(dc, pen);
        HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(HOLLOW_BRUSH));
        Rectangle(dc, 2, 2, std::max(3L, rect.right - 2), std::max(3L, rect.bottom - 2));
        SelectObject(dc, oldBrush);
        SelectObject(dc, oldPen);
        DeleteObject(pen);

        EndPaint(hwnd, &paint);
        return 0;
    }
    }

    return DefWindowProcW(hwnd, message, wParam, lParam);
}

void UpdateZoneOutline()
{
    if (gScreenRectActive.load(std::memory_order_relaxed))
    {
        const int left =
            gScreenRectLeft.load(std::memory_order_relaxed);
        const int top =
            gScreenRectTop.load(std::memory_order_relaxed);
        const int width = std::max(
            1,
            gScreenRectWidth.load(std::memory_order_relaxed));
        const int height = std::max(
            1,
            gScreenRectHeight.load(std::memory_order_relaxed));

        if (!gZoneOutlineWindow || gZoneOutlineOwner != nullptr)
        {
            DestroyZoneOutline();

            gZoneOutlineWindow = CreateWindowExW(
                WS_EX_LAYERED |
                    WS_EX_TRANSPARENT |
                    WS_EX_TOOLWINDOW |
                    WS_EX_NOACTIVATE,
                kZoneOutlineClassName,
                L"",
                WS_POPUP,
                0, 0, 1, 1,
                nullptr,
                nullptr,
                gInstance,
                nullptr);

            if (!gZoneOutlineWindow)
            {
                return;
            }

            gZoneOutlineOwner = nullptr;
            SetLayeredWindowAttributes(
                gZoneOutlineWindow,
                RGB(1, 2, 3),
                255,
                LWA_COLORKEY);
        }

        constexpr int margin = 4;
        SetWindowPos(
            gZoneOutlineWindow,
            HWND_TOPMOST,
            left - margin,
            top - margin,
            std::max(8, width + margin * 2),
            std::max(8, height + margin * 2),
            SWP_NOACTIVATE | SWP_SHOWWINDOW);
        InvalidateRect(gZoneOutlineWindow, nullptr, FALSE);
        return;
    }

    if (!gZoneActive.load(std::memory_order_relaxed))
    {
        if (gZoneOutlineWindow)
        {
            ShowWindow(gZoneOutlineWindow, SW_HIDE);
        }
        return;
    }

    const HWND target = gZoneTarget.load(std::memory_order_relaxed);
    if (!target || !IsWindow(target) || !IsWindowVisible(target) || IsIconic(target))
    {
        if (gZoneOutlineWindow)
        {
            ShowWindow(gZoneOutlineWindow, SW_HIDE);
        }
        return;
    }

    TargetGeometry geometry;
    if (!CaptureTargetGeometry(target, geometry))
    {
        return;
    }

    if (!gZoneOutlineWindow || gZoneOutlineOwner != target)
    {
        DestroyZoneOutline();

        gZoneOutlineWindow = CreateWindowExW(
            WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            kZoneOutlineClassName,
            L"",
            WS_POPUP,
            0, 0, 1, 1,
            target,
            nullptr,
            gInstance,
            nullptr);

        if (!gZoneOutlineWindow)
        {
            return;
        }

        gZoneOutlineOwner = target;
        SetLayeredWindowAttributes(gZoneOutlineWindow, RGB(1, 2, 3), 255, LWA_COLORKEY);
    }

    const double zoneX = gZoneX.load(std::memory_order_relaxed);
    const double zoneY = gZoneY.load(std::memory_order_relaxed);
    const double zoneWidth = gZoneWidth.load(std::memory_order_relaxed);
    const double zoneHeight = gZoneHeight.load(std::memory_order_relaxed);

    const int left =
        geometry.origin.x +
        static_cast<int>(std::lround(zoneX * static_cast<double>(geometry.width)));
    const int top =
        geometry.origin.y +
        static_cast<int>(std::lround(zoneY * static_cast<double>(geometry.height)));
    const int right =
        geometry.origin.x +
        static_cast<int>(std::lround((zoneX + zoneWidth) * static_cast<double>(geometry.width)));
    const int bottom =
        geometry.origin.y +
        static_cast<int>(std::lround((zoneY + zoneHeight) * static_cast<double>(geometry.height)));

    constexpr int margin = 4;
    SetWindowPos(
        gZoneOutlineWindow,
        nullptr,
        left - margin,
        top - margin,
        std::max(8, right - left + margin * 2),
        std::max(8, bottom - top + margin * 2),
        SWP_NOACTIVATE | SWP_NOZORDER | SWP_SHOWWINDOW);
    InvalidateRect(gZoneOutlineWindow, nullptr, FALSE);
}

void CompleteZoneSelection(HWND hwnd)
{
    std::lock_guard lock(gInputMutex);
    ReleaseActiveInputState();
    RECT client{};
    GetClientRect(hwnd, &client);
    const int width = client.right - client.left;
    const int height = client.bottom - client.top;

    const auto ClampCoordinate = [](LONG value, int maximum) -> int
    {
        const int coordinate = static_cast<int>(value);
        if (coordinate < 0)
        {
            return 0;
        }
        if (coordinate > maximum)
        {
            return maximum;
        }
        return coordinate;
    };

    const int left = ClampCoordinate(
        std::min(gZoneDragStart.x, gZoneDragCurrent.x),
        width);
    const int right = ClampCoordinate(
        std::max(gZoneDragStart.x, gZoneDragCurrent.x),
        width);
    const int top = ClampCoordinate(
        std::min(gZoneDragStart.y, gZoneDragCurrent.y),
        height);
    const int bottom = ClampCoordinate(
        std::max(gZoneDragStart.y, gZoneDragCurrent.y),
        height);

    if (right - left < 12 || bottom - top < 12 || width <= 0 || height <= 0)
    {
        DestroyZoneSelector();
        UpdateZoneOutline();
        PostStatus(L"Zone selection cancelled: drag a larger rectangle.");
        return;
    }

    if (gSelectingScreenRect)
    {
        const int virtualX =
            gVirtualDesktopX.load(std::memory_order_relaxed);
        const int virtualY =
            gVirtualDesktopY.load(std::memory_order_relaxed);

        gScreenRectLeft.store(
            virtualX + left,
            std::memory_order_relaxed);
        gScreenRectTop.store(
            virtualY + top,
            std::memory_order_relaxed);
        gScreenRectWidth.store(
            right - left,
            std::memory_order_relaxed);
        gScreenRectHeight.store(
            bottom - top,
            std::memory_order_relaxed);

        gZoneActive.store(false, std::memory_order_relaxed);
        gZoneTarget.store(nullptr, std::memory_order_relaxed);
        gScreenRectActive.store(true, std::memory_order_release);
        gPenTargetGeometry.valid = false;
        gSelectingScreenRect = false;

        DestroyZoneSelector();
        ClearWhiteboardInk();
        SetZoneStatusText();
        UpdateZoneOutline();
        PostStatus(
            L"Screen rect selected. Input now maps to this fixed desktop area regardless of the window underneath.");
        return;
    }

    const HWND target = gTargetWindow.load();
    gScreenRectActive.store(false, std::memory_order_relaxed);
    gZoneTarget.store(target, std::memory_order_relaxed);
    gZoneX.store(static_cast<double>(left) / static_cast<double>(width), std::memory_order_relaxed);
    gZoneY.store(static_cast<double>(top) / static_cast<double>(height), std::memory_order_relaxed);
    gZoneWidth.store(static_cast<double>(right - left) / static_cast<double>(width), std::memory_order_relaxed);
    gZoneHeight.store(static_cast<double>(bottom - top) / static_cast<double>(height), std::memory_order_relaxed);
    gZoneActive.store(true, std::memory_order_release);
    gPenTargetGeometry.valid = false;

    DestroyZoneSelector();
    ClearWhiteboardInk();
    SetZoneStatusText();
    UpdateZoneOutline();
    ActivateTargetWindow(target);
    PostStatus(L"Window zone selected. PencilBridge now maps the iPad into the outlined region.");
}

LRESULT CALLBACK ZoneSelectProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_LBUTTONDOWN:
        gZoneDragging = true;
        gZoneDragStart = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        gZoneDragCurrent = gZoneDragStart;
        SetCapture(hwnd);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;

    case WM_MOUSEMOVE:
        if (gZoneDragging)
        {
            gZoneDragCurrent = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;

    case WM_LBUTTONUP:
        if (gZoneDragging)
        {
            gZoneDragCurrent = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            gZoneDragging = false;
            ReleaseCapture();
            CompleteZoneSelection(hwnd);
        }
        return 0;

    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE)
        {
            DestroyZoneSelector();
            gSelectingScreenRect = false;
            UpdateZoneOutline();
            PostStatus(L"Zone selection cancelled.");
            return 0;
        }
        break;

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT:
    {
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(hwnd, &paint);
        RECT rect{};
        GetClientRect(hwnd, &rect);

        HBRUSH background = CreateSolidBrush(RGB(18, 22, 28));
        FillRect(dc, &rect, background);
        DeleteObject(background);

        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        RECT instruction = rect;
        instruction.top += 16;
        DrawTextW(
            dc,
            gSelectingScreenRect
                ? L"Drag anywhere to define the fixed desktop screen rect  |  Esc to cancel"
                : L"Drag to define the selected-window input zone  |  Esc to cancel",
            -1,
            &instruction,
            DT_CENTER | DT_TOP | DT_SINGLELINE);

        if (gZoneDragging)
        {
            RECT selection{
                std::min(gZoneDragStart.x, gZoneDragCurrent.x),
                std::min(gZoneDragStart.y, gZoneDragCurrent.y),
                std::max(gZoneDragStart.x, gZoneDragCurrent.x),
                std::max(gZoneDragStart.y, gZoneDragCurrent.y)};

            HBRUSH fill = CreateSolidBrush(RGB(0, 100, 120));
            FillRect(dc, &selection, fill);
            DeleteObject(fill);

            HPEN pen = CreatePen(PS_SOLID, 3, RGB(0, 240, 255));
            HGDIOBJ oldPen = SelectObject(dc, pen);
            HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(HOLLOW_BRUSH));
            Rectangle(dc, selection.left, selection.top, selection.right, selection.bottom);
            SelectObject(dc, oldBrush);
            SelectObject(dc, oldPen);
            DeleteObject(pen);
        }

        EndPaint(hwnd, &paint);
        return 0;
    }
    }

    return DefWindowProcW(hwnd, message, wParam, lParam);
}

void BeginZoneSelection()
{
    ReleaseActiveInputState();
    gSelectingScreenRect = false;
    const HWND target = gTargetWindow.load();
    if (!target || !IsWindow(target) || !IsWindowVisible(target))
    {
        PostStatus(L"Select a valid target window first.");
        return;
    }

    ActivateTargetWindow(target);

    TargetGeometry geometry;
    if (!CaptureTargetGeometry(target, geometry))
    {
        PostStatus(L"Could not determine the target client area.");
        return;
    }

    if (gZoneOutlineWindow)
    {
        ShowWindow(gZoneOutlineWindow, SW_HIDE);
    }

    DestroyZoneSelector();
    gZoneDragging = false;

    gZoneSelectWindow = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TOOLWINDOW,
        kZoneSelectClassName,
        L"",
        WS_POPUP | WS_VISIBLE,
        geometry.origin.x,
        geometry.origin.y,
        geometry.width,
        geometry.height,
        target,
        nullptr,
        gInstance,
        nullptr);

    if (!gZoneSelectWindow)
    {
        UpdateZoneOutline();
        PostStatus(L"Could not create the zone selector overlay.");
        return;
    }

    SetLayeredWindowAttributes(gZoneSelectWindow, 0, 150, LWA_ALPHA);
    SetWindowPos(
        gZoneSelectWindow,
        HWND_TOP,
        geometry.origin.x,
        geometry.origin.y,
        geometry.width,
        geometry.height,
        SWP_SHOWWINDOW);
    SetForegroundWindow(gZoneSelectWindow);
    SetFocus(gZoneSelectWindow);
    PostStatus(L"Drag over the part of the target window you want the iPad to control.");
}

void BeginScreenRectSelection()
{
    ReleaseActiveInputState();
    RefreshVirtualDesktopGeometry();

    const int virtualX =
        gVirtualDesktopX.load(std::memory_order_relaxed);
    const int virtualY =
        gVirtualDesktopY.load(std::memory_order_relaxed);
    const int virtualWidth =
        gVirtualDesktopWidth.load(std::memory_order_relaxed);
    const int virtualHeight =
        gVirtualDesktopHeight.load(std::memory_order_relaxed);

    if (virtualWidth <= 1 || virtualHeight <= 1)
    {
        PostStatus(L"Could not determine the virtual desktop bounds.");
        return;
    }

    if (gZoneOutlineWindow)
    {
        ShowWindow(gZoneOutlineWindow, SW_HIDE);
    }

    DestroyZoneSelector();
    gSelectingScreenRect = true;
    gZoneDragging = false;

    gZoneSelectWindow = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
        kZoneSelectClassName,
        L"",
        WS_POPUP | WS_VISIBLE,
        virtualX,
        virtualY,
        virtualWidth,
        virtualHeight,
        nullptr,
        nullptr,
        gInstance,
        nullptr);

    if (!gZoneSelectWindow)
    {
        gSelectingScreenRect = false;
        UpdateZoneOutline();
        PostStatus(L"Could not create the screen-rect selector overlay.");
        return;
    }

    SetLayeredWindowAttributes(
        gZoneSelectWindow,
        0,
        150,
        LWA_ALPHA);
    SetWindowPos(
        gZoneSelectWindow,
        HWND_TOPMOST,
        virtualX,
        virtualY,
        virtualWidth,
        virtualHeight,
        SWP_SHOWWINDOW);
    SetForegroundWindow(gZoneSelectWindow);
    SetFocus(gZoneSelectWindow);
    PostStatus(
        L"Drag anywhere on the desktop to define the fixed PencilBridge screen rect.");
}

void StopServer()
{
    gRunning.store(false);
    gOutboundReady.notify_all();
    ShutdownOpenClientSockets();
    const SOCKET listener = gListenSocket.exchange(INVALID_SOCKET);
    if (listener != INVALID_SOCKET)
    {
        shutdown(listener, SD_BOTH);
        closesocket(listener);
    }
}

// Host controls use logical pixels and native keyboard behavior.
bool IsHostHeading(int id)
{
    return id == ID_CONNECTION_STATE || id == ID_TARGET_HEADING ||
        id == ID_WHITEBOARD_HEADING || id == ID_CLIPBOARD_HEADING || id == ID_ACTIVITY_HEADING;
}

void RebuildHostFonts(HWND hwnd)
{
    HFONT oldFont = gHostFont, oldHeading = gHostHeadingFont;
    gHostFont = CreateFontW(-MulDiv(10, static_cast<int>(gHostDpi), 72), 0, 0, 0,
        FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
        CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    gHostHeadingFont = CreateFontW(-MulDiv(11, static_cast<int>(gHostDpi), 72), 0, 0, 0,
        FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
        CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    for (HWND child = GetWindow(hwnd, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
    {
        HFONT font = IsHostHeading(GetDlgCtrlID(child)) ? gHostHeadingFont : gHostFont;
        SendMessageW(child, WM_SETFONT, font ? reinterpret_cast<WPARAM>(font) :
            reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), TRUE);
    }
    if (oldFont) DeleteObject(oldFont);
    if (oldHeading) DeleteObject(oldHeading);
}

HWND AddHostControl(HWND parent, int id, const wchar_t* cls, const wchar_t* text, DWORD style)
{
    HWND child = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style,
        0, 0, 1, 1, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), gInstance, nullptr);
    if (child) ApplyDarkControlTheme(child);
    return child;
}

HWND AddHostLabel(HWND parent, int id, const wchar_t* text)
{
    return AddHostControl(parent, id, L"STATIC", text, SS_NOPREFIX);
}

HWND AddHostButton(HWND parent, int id, const wchar_t* text)
{
    return AddHostControl(parent, id, L"BUTTON", text, WS_TABSTOP | BS_OWNERDRAW);
}

void LayoutHost(HWND hwnd)
{
    if (!gHostReady) return;
    RECT client{};
    GetClientRect(hwnd, &client);
    const bool compact = client.bottom < HostDip(505);
    const auto layoutSize = [compact](int regularValue, int compactValue) { return compact ? compactValue : regularValue; };
    const int margin = HostDip(layoutSize(16, 12)), gap = HostDip(layoutSize(8, 6));
    const int left = margin;
    const int right = std::max(left + 1, static_cast<int>(client.right) - margin);
    const int width = right - left;
    int y = HostDip(layoutSize(12, 8));
    auto place = [&](int id, int x, int top, int w, int h) {
        MoveWindow(GetDlgItem(hwnd, id), x, top, std::max(1, w), std::max(1, h), TRUE);
    };
    auto full = [&](int id, int h, int after = 4) {
        place(id, left, y, width, HostDip(h));
        y += HostDip(h + after);
    };
    const int row = HostDip(layoutSize(32, 28));
    full(ID_CONNECTION_STATE, layoutSize(24, 22), layoutSize(3, 2));
    const int copyWidth = HostDip(124);
    place(ID_URL_EDIT, left, y, width - copyWidth - gap, row);
    place(ID_COPY_ADDRESS, right - copyWidth, y, copyWidth, row);
    y += row + HostDip(layoutSize(4, 3));
    full(ID_CONNECTION_HINT, layoutSize(19, 18), layoutSize(12, 8));
    full(ID_TARGET_HEADING, layoutSize(23, 21), layoutSize(3, 2));
    const int refreshWidth = HostDip(84), focusWidth = HostDip(102);
    const int comboWidth = width - refreshWidth - focusWidth - 2 * gap;
    place(ID_TARGET_COMBO, left, y + HostDip(2), comboWidth, HostDip(300));
    SendMessageW(gTargetCombo, CB_SETDROPPEDWIDTH, static_cast<WPARAM>(width), 0);
    place(ID_REFRESH_BUTTON, left + comboWidth + gap, y, refreshWidth, row);
    place(ID_FOCUS_TARGET, right - focusWidth, y, focusWidth, row);
    y += row + gap;
    const int third = (width - 2 * gap) / 3;
    auto three = [&](int a, int b, int d) {
        place(a, left, y, third, row);
        place(b, left + third + gap, y, third, row);
        place(d, left + 2 * (third + gap), y, width - 2 * (third + gap), row);
    };
    three(ID_SELECT_ZONE_BUTTON, ID_SELECT_SCREEN_RECT_BUTTON, ID_CLEAR_ZONE_BUTTON);
    y += row + HostDip(layoutSize(5, 3));
    full(ID_MAPPING_STATE, layoutSize(21, 20), layoutSize(10, 6));
    full(ID_WHITEBOARD_HEADING, layoutSize(23, 21), layoutSize(3, 2));
    three(ID_WHITEBOARD_TOGGLE, ID_WHITEBOARD_CLIP, ID_WHITEBOARD_CLEAR);
    y += row + HostDip(layoutSize(10, 6));
    full(ID_CLIPBOARD_HEADING, layoutSize(23, 21), layoutSize(3, 2));
    const int sendWidth = HostDip(170);
    place(ID_SEND_CLIPBOARD_BUTTON, left, y, sendWidth, row);
    place(ID_AUTO_CLIPBOARD_CHECK, left + sendWidth + gap, y, width - sendWidth - gap, row);
    y += row + HostDip(layoutSize(4, 3));
    full(ID_CLIPBOARD_HINT, layoutSize(19, 18), layoutSize(10, 6));
    full(ID_ACTIVITY_HEADING, layoutSize(23, 21), layoutSize(3, 2));
    place(ID_ACTIVITY_EDIT, left, y, width, std::max(HostDip(42), static_cast<int>(client.bottom) - y - margin));
}

void SetHostText(HWND control, const std::wstring& text)
{
    if (!control) return;
    std::wstring previous(static_cast<size_t>(GetWindowTextLengthW(control)) + 1, L'\0');
    const int length = GetWindowTextW(control, previous.data(), static_cast<int>(previous.size()));
    previous.resize(static_cast<size_t>(std::max(0, length)));
    if (previous != text) SetWindowTextW(control, text.c_str());
}

void SetHostEnabled(HWND hwnd, int id, bool enabled)
{
    HWND control = GetDlgItem(hwnd, id);
    if (control && (IsWindowEnabled(control) != FALSE) != enabled)
        EnableWindow(control, enabled ? TRUE : FALSE);
}

void UpdateHostDashboard(HWND hwnd)
{
    if (!gHostReady) return;
    const bool connected = gWebSocketClient.load() != INVALID_SOCKET;
    const bool listening = gListenSocket.load() != INVALID_SOCKET && !gServerFailed.load();
    SetHostText(GetDlgItem(hwnd, ID_CONNECTION_STATE),
        connected ? L"Connected  |  iPad online" :
        gServerFailed.load() ? L"Server unavailable" :
        listening ? L"Waiting for iPad" : L"Starting server...");
    SetHostText(GetDlgItem(hwnd, ID_CONNECTION_HINT),
        gServerFailed.load() ? L"See Activity for the error. Restart after resolving it." :
        L"Open this address in Safari on the same trusted LAN.");
    const HWND target = gTargetWindow.load();
    const bool targetExists = target && IsWindow(target) && IsWindowVisible(target);
    RECT mapping{};
    const bool mappingValid = GetCurrentMappingRect(mapping);
    const bool screen = gScreenRectActive.load(), zone = gZoneActive.load();
    std::wstring mappingText;
    if (!mappingValid)
        mappingText = targetExists ? L"Mapping unavailable  |  Restore the target window" : L"No active mapping  |  Select a window or screen rectangle";
    else
    {
        mappingText = screen ? L"Screen rectangle" : zone ? L"Window zone" : L"Full selected window";
        mappingText += L"  |  " + std::to_wstring(mapping.right - mapping.left) +
            L" x " + std::to_wstring(mapping.bottom - mapping.top) + L" px";
    }
    SetHostText(gZoneText, mappingText);
    const LRESULT checked = gWhiteboardActive.load() ? BST_CHECKED : BST_UNCHECKED;
    if (SendMessageW(gWhiteboardToggle, BM_GETCHECK, 0, 0) != checked)
        SendMessageW(gWhiteboardToggle, BM_SETCHECK, checked, 0);
    bool hasInk = false;
    {
        std::lock_guard lock(gWhiteboardMutex);
        hasInk = !gWhiteboardSegments.empty();
    }
    const bool imageAvailable = IsClipboardFormatAvailable(CF_BITMAP) ||
        IsClipboardFormatAvailable(CF_DIBV5) || IsClipboardFormatAvailable(CF_DIB);
    SetHostEnabled(hwnd, ID_FOCUS_TARGET, targetExists);
    SetHostEnabled(hwnd, ID_SELECT_ZONE_BUTTON, targetExists && !IsIconic(target));
    SetHostEnabled(hwnd, ID_CLEAR_ZONE_BUTTON, screen || zone);
    SetHostEnabled(hwnd, ID_WHITEBOARD_TOGGLE, mappingValid || gWhiteboardActive.load());
    SetHostEnabled(hwnd, ID_WHITEBOARD_CLIP, mappingValid && hasInk);
    SetHostEnabled(hwnd, ID_WHITEBOARD_CLEAR, hasInk);
    SetHostEnabled(hwnd, ID_SEND_CLIPBOARD_BUTTON, connected && imageAvailable);
    SetHostEnabled(hwnd, ID_COPY_ADDRESS, listening);
    SetHostText(GetDlgItem(hwnd, ID_CLIPBOARD_HINT),
        !connected ? L"Connect the iPad to send images for markup." :
        imageAvailable ? L"Image ready to send. Returned markup is copied to this PC." :
        L"Copy an image or take a screenshot to send it to the iPad.");
}

void CopyHostAddress(HWND hwnd)
{
    const int length = GetWindowTextLengthW(gUrlText);
    if (length <= 0) return;
    std::wstring address(static_cast<size_t>(length) + 1, L'\0');
    GetWindowTextW(gUrlText, address.data(), length + 1);
    HGLOBAL data = GlobalAlloc(GMEM_MOVEABLE, address.size() * sizeof(wchar_t));
    if (!data) { AppendHostActivity(L"Could not allocate clipboard address."); return; }
    void* memory = GlobalLock(data);
    if (!memory) { GlobalFree(data); AppendHostActivity(L"Could not prepare address."); return; }
    std::memcpy(memory, address.data(), address.size() * sizeof(wchar_t));
    GlobalUnlock(data);
    if (!OpenClipboard(hwnd)) { GlobalFree(data); AppendHostActivity(L"Clipboard busy; try Copy address again."); return; }
    const bool copied = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, data) != nullptr;
    CloseClipboard();
    if (!copied) GlobalFree(data);
    AppendHostActivity(copied ? L"iPad address copied to clipboard." : L"Could not copy address.");
}

void DrawHostButton(const DRAWITEMSTRUCT& item)
{
    const bool disabled = (item.itemState & ODS_DISABLED) != 0;
    const bool pressed = (item.itemState & ODS_SELECTED) != 0;
    const bool focused = (item.itemState & ODS_FOCUS) != 0;
    const bool primary = item.CtlID == ID_SEND_CLIPBOARD_BUTTON || item.CtlID == ID_COPY_ADDRESS;
    const COLORREF background = disabled ? RGB(27, 30, 37) :
        pressed ? RGB(48, 59, 74) : primary ? RGB(34, 54, 81) : kDarkControl;
    HBRUSH brush = CreateSolidBrush(background);
    HPEN pen = CreatePen(PS_SOLID, 1, focused ? RGB(130, 181, 255) :
        primary && !disabled ? RGB(81, 119, 171) : RGB(57, 65, 77));
    HGDIOBJ oldBrush = SelectObject(item.hDC, brush);
    HGDIOBJ oldPen = SelectObject(item.hDC, pen);
    RECT bounds = item.rcItem;
    FillRect(item.hDC, &bounds, gDarkBackgroundBrush);
    RoundRect(item.hDC, bounds.left, bounds.top, bounds.right, bounds.bottom, HostDip(7), HostDip(7));
    SelectObject(item.hDC, oldPen);
    SelectObject(item.hDC, oldBrush);
    DeleteObject(pen);
    DeleteObject(brush);
    wchar_t label[128]{};
    GetWindowTextW(item.hwndItem, label, static_cast<int>(std::size(label)));
    HGDIOBJ previousFont = nullptr;
    if (gHostFont) previousFont = SelectObject(item.hDC, gHostFont);
    SetBkMode(item.hDC, TRANSPARENT);
    SetTextColor(item.hDC, disabled ? kMutedText :
        item.CtlID == ID_WHITEBOARD_CLEAR ? RGB(255, 193, 193) : kDarkText);
    RECT text = bounds;
    InflateRect(&text, -HostDip(5), 0);
    DrawTextW(item.hDC, label, -1, &text, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    if (previousFont) SelectObject(item.hDC, previousFont);
    if (focused && !(item.itemState & ODS_NOFOCUSRECT))
    {
        InflateRect(&bounds, -HostDip(3), -HostDip(3));
        DrawFocusRect(item.hDC, &bounds);
    }
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_CREATE:
    {
        gHostDpi = GetDpiForWindow(hwnd);
        if (!gHostDpi) gHostDpi = 96;
        AddHostLabel(hwnd, ID_CONNECTION_STATE, L"Starting server...");
        gUrlText = AddHostControl(hwnd, ID_URL_EDIT, L"EDIT", L"Starting...",
            WS_TABSTOP | ES_READONLY | ES_AUTOHSCROLL | WS_BORDER);
        AddHostButton(hwnd, ID_COPY_ADDRESS, L"Copy address");
        AddHostLabel(hwnd, ID_CONNECTION_HINT, L"Open this address in Safari on the same trusted LAN.");
        AddHostLabel(hwnd, ID_TARGET_HEADING, L"Input target");
        gTargetCombo = AddHostControl(hwnd, ID_TARGET_COMBO, L"COMBOBOX", L"",
            WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL);
        AddHostButton(hwnd, ID_REFRESH_BUTTON, L"Refresh");
        AddHostButton(hwnd, ID_FOCUS_TARGET, L"Focus target");
        AddHostButton(hwnd, ID_SELECT_ZONE_BUTTON, L"Select window zone");
        AddHostButton(hwnd, ID_SELECT_SCREEN_RECT_BUTTON, L"Select screen rect");
        AddHostButton(hwnd, ID_CLEAR_ZONE_BUTTON, L"Reset mapping");
        gZoneText = AddHostLabel(hwnd, ID_MAPPING_STATE, L"No active mapping");
        AddHostLabel(hwnd, ID_WHITEBOARD_HEADING, L"Whiteboard");
        gWhiteboardToggle = AddHostControl(hwnd, ID_WHITEBOARD_TOGGLE, L"BUTTON",
            L"Enable overlay", WS_TABSTOP | BS_AUTOCHECKBOX);
        AddHostButton(hwnd, ID_WHITEBOARD_CLIP, L"Clip to clipboard");
        AddHostButton(hwnd, ID_WHITEBOARD_CLEAR, L"Clear ink");
        AddHostLabel(hwnd, ID_CLIPBOARD_HEADING, L"Image markup");
        AddHostButton(hwnd, ID_SEND_CLIPBOARD_BUTTON, L"Send image to iPad");
        gAutoClipboardCheck = AddHostControl(hwnd, ID_AUTO_CLIPBOARD_CHECK, L"BUTTON",
            L"Auto-send copied images", WS_TABSTOP | BS_AUTOCHECKBOX);
        SendMessageW(gAutoClipboardCheck, BM_SETCHECK, BST_CHECKED, 0);
        AddHostLabel(hwnd, ID_CLIPBOARD_HINT, L"Connect the iPad to send images for markup.");
        AddHostLabel(hwnd, ID_ACTIVITY_HEADING, L"Activity");
        gStatusText = AddHostControl(hwnd, ID_ACTIVITY_EDIT, L"EDIT", L"",
            WS_TABSTOP | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL | WS_BORDER);
        if (!gUrlText || !gTargetCombo || !gZoneText || !gWhiteboardToggle || !gAutoClipboardCheck || !gStatusText)
            return -1;
        RebuildHostFonts(hwnd);
        SendMessageW(gUrlText, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN,
            MAKELPARAM(HostDip(6), HostDip(6)));
        SendMessageW(gStatusText, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN,
            MAKELPARAM(HostDip(6), HostDip(6)));
        ApplyDarkWindowTheme(hwnd);
        gHostReady = true;
        LayoutHost(hwnd);
        UpdateHostDashboard(hwnd);
        AddClipboardFormatListener(hwnd);
        SetTimer(hwnd, ID_ZONE_TRACK_TIMER, 100, nullptr);
        SetTimer(hwnd, ID_WHITEBOARD_TIMER, 16, nullptr);
        return 0;
    }

    case WM_DRAWITEM:
        if (lParam && reinterpret_cast<const DRAWITEMSTRUCT*>(lParam)->CtlType == ODT_BUTTON)
        {
            DrawHostButton(*reinterpret_cast<const DRAWITEMSTRUCT*>(lParam));
            return TRUE;
        }
        break;

    case WM_GETMINMAXINFO:
    {
        auto* limits = reinterpret_cast<MINMAXINFO*>(lParam);
        UINT dpi = GetDpiForWindow(hwnd);
        if (!dpi) dpi = gHostDpi;
        RECT minimum{0, 0, MulDiv(kHostMinWidth, static_cast<int>(dpi), 96),
            MulDiv(kHostMinHeight, static_cast<int>(dpi), 96)};
        AdjustWindowRectExForDpi(&minimum, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
        limits->ptMinTrackSize.x = minimum.right - minimum.left;
        limits->ptMinTrackSize.y = minimum.bottom - minimum.top;
        return 0;
    }
    case WM_DPICHANGED:
    {
        gHostDpi = HIWORD(wParam);
        RebuildHostFonts(hwnd);
        SendMessageW(gUrlText, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN,
            MAKELPARAM(HostDip(6), HostDip(6)));
        SendMessageW(gStatusText, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN,
            MAKELPARAM(HostDip(6), HostDip(6)));
        const auto* suggested = reinterpret_cast<const RECT*>(lParam);
        SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
            suggested->right - suggested->left, suggested->bottom - suggested->top,
            SWP_NOZORDER | SWP_NOACTIVATE);
        LayoutHost(hwnd);
        return 0;
    }

    case WM_COMMAND:
        if (LOWORD(wParam) == ID_COPY_ADDRESS && HIWORD(wParam) == BN_CLICKED)
        {
            CopyHostAddress(hwnd);
            return 0;
        }
        if (LOWORD(wParam) == ID_FOCUS_TARGET && HIWORD(wParam) == BN_CLICKED)
        {
            const int index = static_cast<int>(SendMessageW(gTargetCombo, CB_GETCURSEL, 0, 0));
            SelectComboIndex(index, true);
            return 0;
        }
        if (LOWORD(wParam) == ID_REFRESH_BUTTON && HIWORD(wParam) == BN_CLICKED)
        {
            RefreshWindows();
            UpdateHostDashboard(hwnd);
            return 0;
        }
        if (LOWORD(wParam) == ID_TARGET_COMBO && HIWORD(wParam) == CBN_SELCHANGE)
        {
            const int index = static_cast<int>(SendMessageW(gTargetCombo, CB_GETCURSEL, 0, 0));
            SelectComboIndex(index, false);
            UpdateHostDashboard(hwnd);
            return 0;
        }
        if (LOWORD(wParam) == ID_SELECT_ZONE_BUTTON && HIWORD(wParam) == BN_CLICKED)
        {
            BeginZoneSelection();
            return 0;
        }
        if (LOWORD(wParam) == ID_SELECT_SCREEN_RECT_BUTTON &&
            HIWORD(wParam) == BN_CLICKED)
        {
            BeginScreenRectSelection();
            return 0;
        }
        if (LOWORD(wParam) == ID_CLEAR_ZONE_BUTTON && HIWORD(wParam) == BN_CLICKED)
        {
            ClearZone();
            UpdateHostDashboard(hwnd);
            PostStatus(L"Mapping reset to the selected window.");
            return 0;
        }
        if (LOWORD(wParam) == ID_WHITEBOARD_TOGGLE &&
            HIWORD(wParam) == BN_CLICKED)
        {
            const LRESULT checked =
                SendMessageW(
                    gWhiteboardToggle,
                    BM_GETCHECK,
                    0,
                    0);
            SetWhiteboardActive(checked == BST_CHECKED);
            UpdateHostDashboard(hwnd);
            return 0;
        }
        if (LOWORD(wParam) == ID_WHITEBOARD_CLIP &&
            HIWORD(wParam) == BN_CLICKED)
        {
            ClipWhiteboardToClipboard();
            return 0;
        }
        if (LOWORD(wParam) == ID_WHITEBOARD_CLEAR &&
            HIWORD(wParam) == BN_CLICKED)
        {
            ClearWhiteboardInk();
            UpdateHostDashboard(hwnd);
            return 0;
        }
        if (LOWORD(wParam) == ID_SEND_CLIPBOARD_BUTTON && HIWORD(wParam) == BN_CLICKED)
        {
            SendClipboardToIpad();
            return 0;
        }
        if (LOWORD(wParam) == ID_AUTO_CLIPBOARD_CHECK && HIWORD(wParam) == BN_CLICKED)
        {
            const LRESULT checked = SendMessageW(gAutoClipboardCheck, BM_GETCHECK, 0, 0);
            gAutoSendClipboard.store(checked == BST_CHECKED, std::memory_order_relaxed);
            PostStatus(
                checked == BST_CHECKED
                    ? L"Automatic clipboard image markup enabled."
                    : L"Automatic clipboard image markup disabled.");
            return 0;
        }
        break;

    case WM_CTLCOLORSTATIC:
    {
        HDC dc = reinterpret_cast<HDC>(wParam);
        const int id = GetDlgCtrlID(reinterpret_cast<HWND>(lParam));
        if (id == ID_URL_EDIT || id == ID_ACTIVITY_EDIT)
        {
            SetTextColor(dc, kDarkText);
            SetBkColor(dc, kDarkControl);
            return reinterpret_cast<LRESULT>(gDarkControlBrush);
        }
        COLORREF color = kDarkText;
        if (id == ID_CONNECTION_STATE)
            color = gWebSocketClient.load() != INVALID_SOCKET ? kConnectedText : kWarningText;
        else if (id == ID_CONNECTION_HINT || id == ID_CLIPBOARD_HINT || id == ID_MAPPING_STATE)
            color = kMutedText;
        SetTextColor(dc, color);
        SetBkColor(dc, kDarkBackground);
        SetBkMode(dc, TRANSPARENT);
        return reinterpret_cast<LRESULT>(gDarkBackgroundBrush);
    }

    case WM_CTLCOLORBTN:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
    {
        HDC dc = reinterpret_cast<HDC>(wParam);
        SetTextColor(dc, kDarkText);
        SetBkColor(dc, kDarkControl);
        return reinterpret_cast<LRESULT>(gDarkControlBrush);
    }

    case WM_CLIPBOARDUPDATE:
        UpdateHostDashboard(hwnd);
        if (gIgnoreNextClipboardUpdate.exchange(false, std::memory_order_relaxed))
        {
            return 0;
        }
        if (gAutoSendClipboard.load(std::memory_order_relaxed) &&
            (IsClipboardFormatAvailable(CF_BITMAP) ||
             IsClipboardFormatAvailable(CF_DIBV5) ||
             IsClipboardFormatAvailable(CF_DIB)))
        {
            SendClipboardToIpad();
        }
        return 0;

    case WM_TIMER:
        if (wParam == ID_ZONE_TRACK_TIMER)
        {
            UpdateZoneOutline();
            UpdateWhiteboardOverlay();
            RECT mapping{};
            const bool valid = GetCurrentMappingRect(mapping);
            if (!valid && !gWhiteboardActive.load())
            {
                std::lock_guard lock(gInputMutex);
                if (gPenDown || gPenInRange || gTouchDown ||
                    std::any_of(gGestureTouches.begin(), gGestureTouches.end(), [](const auto& t) { return t.active; }))
                    ReleaseActiveInputState();
            }
            const int w = valid ? mapping.right - mapping.left : 0;
            const int h = valid ? mapping.bottom - mapping.top : 0;
            const int oldW = gMappingWidth.exchange(w);
            const int oldH = gMappingHeight.exchange(h);
            if (oldW != w || oldH != h) SendWhiteboardStateToBrowser();
            UpdateHostDashboard(hwnd);
            return 0;
        }
        if (wParam == ID_WHITEBOARD_TIMER)
        {
            if (gWhiteboardWindow && IsWindowVisible(gWhiteboardWindow) && gWhiteboardActive.load() && gInkSurface.Dirty())
                InvalidateRect(gWhiteboardWindow, nullptr, FALSE);
            return 0;
        }
        break;

    case WM_APP_WHITEBOARD:
        UpdateWhiteboardOverlay();
        UpdateHostDashboard(hwnd);
        return 0;
    case WM_APP_CLIP_WHITEBOARD:
        ClipWhiteboardToClipboard();
        return 0;

    case WM_DISPLAYCHANGE:
        ReleaseActiveInputState();
        RefreshVirtualDesktopGeometry();
        return 0;

    case WM_SIZE:
        if (wParam != SIZE_MINIMIZED) LayoutHost(hwnd);
        return 0;

    case WM_APP_STATUS:
    {
        auto* text = reinterpret_cast<std::wstring*>(lParam);
        if (text)
        {
            AppendHostActivity(*text);
            UpdateHostDashboard(hwnd);
            delete text;
        }
        return 0;
    }

    case WM_DESTROY:
        gHostReady = false;
        RemoveClipboardFormatListener(hwnd);
        KillTimer(hwnd, ID_ZONE_TRACK_TIMER);
        KillTimer(hwnd, ID_WHITEBOARD_TIMER);
        StopServer();
        DestroyZoneSelector();
        DestroyZoneOutline();
        DestroyWhiteboardOverlay();
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(hwnd, message, wParam, lParam);
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand)
{
    gInstance = instance;
    gUiThreadId = GetCurrentThreadId();
    gDarkBackgroundBrush = CreateSolidBrush(kDarkBackground);
    gDarkControlBrush = CreateSolidBrush(kDarkControl);
    const HRESULT comResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    RefreshVirtualDesktopGeometry();

    gPenDevice = CreateSyntheticPointerDevice(PT_PEN, 1, POINTER_FEEDBACK_NONE);
    gTouchInjectionReady =
        InitializeTouchInjection(10, TOUCH_FEEDBACK_NONE) != FALSE;
    if (!gTouchInjectionReady)
    {
        PostStatus(
            L"Warning: Windows touch injection initialization failed.");
    }

    const wchar_t kClassName[] = L"PencilBridgeWindow";

    WNDCLASSW windowClass{};
    windowClass.lpfnWndProc = WindowProc;
    windowClass.hInstance = instance;
    windowClass.lpszClassName = kClassName;
    windowClass.hCursor = LoadCursor(nullptr, IDC_ARROW);
    windowClass.hbrBackground = gDarkBackgroundBrush;

    if (!RegisterClassW(&windowClass))
    {
        MessageBoxW(nullptr, L"Could not register PencilBridge window class.", L"PencilBridge", MB_ICONERROR);
        return 1;
    }

    WNDCLASSW zoneSelectClass{};
    zoneSelectClass.lpfnWndProc = ZoneSelectProc;
    zoneSelectClass.hInstance = instance;
    zoneSelectClass.lpszClassName = kZoneSelectClassName;
    zoneSelectClass.hCursor = LoadCursor(nullptr, IDC_CROSS);
    zoneSelectClass.hbrBackground = reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));

    WNDCLASSW zoneOutlineClass{};
    zoneOutlineClass.lpfnWndProc = ZoneOutlineProc;
    zoneOutlineClass.hInstance = instance;
    zoneOutlineClass.lpszClassName = kZoneOutlineClassName;
    zoneOutlineClass.hCursor = LoadCursor(nullptr, IDC_ARROW);
    zoneOutlineClass.hbrBackground = reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));

    WNDCLASSW whiteboardClass{};
    whiteboardClass.lpfnWndProc = WhiteboardProc;
    whiteboardClass.hInstance = instance;
    whiteboardClass.lpszClassName = kWhiteboardClassName;
    whiteboardClass.hCursor = LoadCursor(nullptr, IDC_ARROW);
    whiteboardClass.hbrBackground =
        reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));

    if (!RegisterClassW(&zoneSelectClass) ||
        !RegisterClassW(&zoneOutlineClass) ||
        !RegisterClassW(&whiteboardClass))
    {
        MessageBoxW(
            nullptr,
            L"Could not register PencilBridge overlay classes.",
            L"PencilBridge",
            MB_ICONERROR);
        return 1;
    }

    const UINT initialDpi = GetDpiForSystem();
    RECT hostRect{0, 0, MulDiv(650, static_cast<int>(initialDpi), 96),
        MulDiv(540, static_cast<int>(initialDpi), 96)};
    AdjustWindowRectExForDpi(&hostRect, WS_OVERLAPPEDWINDOW, FALSE, 0, initialDpi);
    gMainWindow = CreateWindowExW(
        0,
        kClassName,
        L"PencilBridge",
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        hostRect.right - hostRect.left,
        hostRect.bottom - hostRect.top,
        nullptr,
        nullptr,
        instance,
        nullptr);

    if (!gMainWindow)
    {
        MessageBoxW(nullptr, L"Could not create PencilBridge window.", L"PencilBridge", MB_ICONERROR);
        if (gPenDevice)
        {
            DestroySyntheticPointerDevice(gPenDevice);
        }
        return 1;
    }

    ApplyDarkWindowTheme(gMainWindow);
    ShowWindow(gMainWindow, showCommand);
    UpdateWindow(gMainWindow);

    RefreshWindows();

    WSADATA addressWsa{};
    std::string ip = "127.0.0.1";
    if (WSAStartup(MAKEWORD(2, 2), &addressWsa) == 0)
    {
        ip = GetLocalIPv4();
        WSACleanup();
    }

    const std::wstring url =
        L"http://" + std::wstring(ip.begin(), ip.end()) + L":8765";
    SetWindowTextW(gUrlText, url.c_str());

    if (!gPenDevice)
    {
        AppendHostActivity(L"Warning: Windows synthetic pen device creation failed. Finger mouse can still work.");
    }

    RECT initialMapping{};
    if (GetCurrentMappingRect(initialMapping))
    {
        gMappingWidth.store(initialMapping.right - initialMapping.left);
        gMappingHeight.store(initialMapping.bottom - initialMapping.top);
    }
    gOutboundThread = std::thread(OutboundMain);
    gServerThread = std::thread(ServerMain);

    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0)
    {
        if (gHostReady && (message.hwnd == gMainWindow || IsChild(gMainWindow, message.hwnd)) &&
            IsDialogMessageW(gMainWindow, &message)) continue;
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    StopServer();
    if (gServerThread.joinable())
    {
        gServerThread.join();
    }
    if (gOutboundThread.joinable()) gOutboundThread.join();
    ReleaseActiveInputState();

    if (gPenDevice)
    {
        DestroySyntheticPointerDevice(gPenDevice);
        gPenDevice = nullptr;
    }


    if (SUCCEEDED(comResult))
    {
        CoUninitialize();
    }

    if (gHostFont) DeleteObject(gHostFont);
    if (gHostHeadingFont) DeleteObject(gHostHeadingFont);
    if (gDarkControlBrush)
    {
        DeleteObject(gDarkControlBrush);
        gDarkControlBrush = nullptr;
    }
    if (gDarkBackgroundBrush)
    {
        DeleteObject(gDarkBackgroundBrush);
        gDarkBackgroundBrush = nullptr;
    }

    return 0;
}
