// Run one original game from a disposable install. Observe only its window title,
// exit status and connection count. No process attachment or network payloads.
#include "net.hpp"
#include <bcrypt.h>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>
#include <windows.h>

namespace fs = std::filesystem;

static std::string verifyImage(const fs::path &path, std::ostream &report) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input || input.tellg() <= 0 || input.tellg() > 32 * 1024 * 1024)
        throw std::runtime_error("Expected build 00052 in Binaries next to this checker.");
    std::vector<BYTE> bytes(static_cast<size_t>(input.tellg()));
    if (!input.seekg(0).read(reinterpret_cast<char *>(bytes.data()), bytes.size()))
        throw std::runtime_error("Cannot read SA2.exe.");
    IMAGE_DOS_HEADER dos{};
    if (bytes.size() < sizeof dos)
        throw std::runtime_error("Missing DOS header.");
    std::memcpy(&dos, bytes.data(), sizeof dos);
    IMAGE_FILE_HEADER header{};
    if (dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < 0 ||
        size_t(dos.e_lfanew) + 4 + sizeof header > bytes.size() ||
        std::memcmp(bytes.data() + dos.e_lfanew, "PE\0\0", 4))
        throw std::runtime_error("Invalid Windows executable.");
    std::memcpy(&header, bytes.data() + dos.e_lfanew + 4, sizeof header);
    report << "Large address aware: "
           << ((header.Characteristics & IMAGE_FILE_LARGE_ADDRESS_AWARE) ? "yes" : "no") << '\n';
    BCRYPT_ALG_HANDLE provider{};
    BYTE digest[32];
    if (BCryptOpenAlgorithmProvider(&provider, BCRYPT_SHA256_ALGORITHM, nullptr, 0))
        throw std::runtime_error("Cannot open Windows SHA256 provider.");
    const auto status = BCryptHash(provider, nullptr, 0, bytes.data(), ULONG(bytes.size()), digest, 32);
    BCryptCloseAlgorithmProvider(provider, 0);
    if (status)
        throw std::runtime_error("Cannot verify SA2.exe.");
    const char hex[] = "0123456789abcdef";
    std::string result;
    for (BYTE x : digest) {
        result += hex[x >> 4];
        result += hex[x & 15];
    }
    return result;
}

struct Observation {
    DWORD pid;
    bool dialog = false;
};

static BOOL CALLBACK observe(HWND window, LPARAM param) {
    auto &game = *reinterpret_cast<Observation *>(param);
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    if (pid == game.pid && IsWindowVisible(window)) {
        wchar_t title[64]{};
        GetWindowTextW(window, title, 64);
        if (wcscmp(title, L"CodeMon Error") == 0)
            game.dialog = true;
    }
    return TRUE;
}

static int run(const fs::path &root, bool win32, bool fromRoot, std::ostream &report) {
    const auto arch = win32 ? "Win32" : "Win64";
    const auto folder = root / "Binaries" / arch;
    const auto exe = folder / "SA2.exe";
    const auto hash = verifyImage(exe, report);
    report << arch << " SA2.exe SHA256 " << hash << std::endl;
    if (hash != (win32 ? "98d22362baf3a59aaf644698707474b3e37d42502802df1bae767ac5f7038e6b"
                       : "eb7f40ad035dfb9e3b17ce95409820af7b37913b1b96fb30d070e8352d4c0f43"))
        throw std::runtime_error("Different game executable. Launch cancelled.");
    if (!fs::is_regular_file(root / "SA2Game/Script/SA2Game.u") || !fs::is_directory(root / "Engine"))
        throw std::runtime_error("Incomplete original game directory. Launch cancelled.");
    net::init();
    auto listener = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int size = sizeof(addr);
    if (bind(listener, reinterpret_cast<sockaddr *>(&addr), size) || listen(listener, 4) ||
        getsockname(listener, reinterpret_cast<sockaddr *>(&addr), &size))
        throw std::runtime_error("Local listener failed.");
    const auto port = ntohs(addr.sin_port);
    auto control = net::dial("127.0.0.1", std::to_string(port));
    auto peer = accept(listener, nullptr, nullptr);
    if (peer == net::invalid)
        throw std::runtime_error("Local control failed.");
    net::close(peer);
    net::close(control);
    net::configure(listener);
    report << "Loopback control passed on port " << port << std::endl;

    std::wstring command = L"\"" + exe.wstring() + L"\" -LobbyServerIP=127.0.0.1 -LobbyServerPort=" +
                           std::to_wstring(port) + L" -MessengerServerDomain=127.0.0.1";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION proc{};
    report << "Working directory: " << (fromRoot ? "game root" : "executable folder") << std::endl;
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr,
                        (fromRoot ? root : folder).c_str(), &startup, &proc))
        throw std::runtime_error("Windows launch failed, error " + std::to_string(GetLastError()));
    CloseHandle(proc.hThread);
    Observation game{proc.dwProcessId};
    int connections = 0;
    const auto start = GetTickCount64();
    DWORD wait;
    do {
        if (!game.dialog) {
            EnumWindows(observe, reinterpret_cast<LPARAM>(&game));
            if (game.dialog)
                report << "First CodeMon Error dialog after " << GetTickCount64() - start << " ms"
                       << std::endl;
        }
        wait = WaitForSingleObject(proc.hProcess, 100);
        peer = accept(listener, nullptr, nullptr);
        if (peer != net::invalid) {
            ++connections;
            net::close(peer);
        } else if (!net::blocked())
            throw std::runtime_error("Listener stopped. Test inconclusive.");
    } while (wait == WAIT_TIMEOUT && GetTickCount64() - start < 30000);
    DWORD status = 0;
    if (wait == WAIT_OBJECT_0 && GetExitCodeProcess(proc.hProcess, &status))
        report << "Game exit 0x" << std::hex << status << std::dec << " after "
               << GetTickCount64() - start << " ms\n";
    else if (wait == WAIT_TIMEOUT)
        report << "Still running after 30 seconds. Game left open.\n";
    else
        throw std::runtime_error("Could not check process status.");
    report << "CodeMon Error dialog observed: " << (game.dialog ? "yes" : "no")
           << "\nAdditional TCP connections: " << connections << std::endl;
    CloseHandle(proc.hProcess);
    net::close(listener);
    WSACleanup();
    return connections ? 0 : 3;
}

int main(int argc, char **argv) {
    wchar_t path[32768];
    const auto n = GetModuleFileNameW(nullptr, path, 32768);
    if (!n || n == 32768)
        return 2;
    bool win32 = false, fromRoot = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg(argv[i]);
        if (arg == "--win32")
            win32 = true;
        else if (arg == "--root")
            fromRoot = true;
        else {
            std::cerr << "Usage: SA2-Startup-Check.exe [--win32] [--root]\n";
            return 2;
        }
    }
    const auto root = fs::path(path).parent_path();
    std::string name = win32 ? "SA2-check-32" : "SA2-check-64";
    const auto reportPath = root / (name + (fromRoot ? "-root.txt" : ".txt"));
    std::ofstream report(reportPath);
    if (!report) {
        MessageBoxW(nullptr, L"Run this in a writable copy of the original game.", L"SA2 check", MB_OK);
        return 1;
    }
    std::cout << "Checking original SA2 startup for up to 30 seconds. See SA2-check-*.txt.\n";
    try {
        return run(root, win32, fromRoot, report);
    } catch (const std::exception &error) {
        report << error.what() << std::endl;
        return 1;
    }
}
