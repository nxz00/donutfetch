#include <sys/ioctl.h>
#include <poll.h>
#include <sys/statvfs.h>
#include <sys/utsname.h>
#include <termios.h>
#include <unistd.h>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
using std::string;

volatile std::sig_atomic_t ende = 0;
void stopp(int) { ende = 1; }

string cmd(const char* c) {
    FILE* p = popen(c, "r");
    if (!p) return "?";
    char buf[256] = {0};
    if (!fgets(buf, sizeof buf, p)) buf[0] = 0;
    pclose(p);
    string s = buf;
    s.erase(0, s.find_first_not_of(" \t"));
    while (!s.empty() && s.back() == '\n') s.pop_back();
    return s.empty() ? "?" : s;
}

string feld(const string& datei, const string& key) {
    std::ifstream f(datei);
    string z;
    while (std::getline(f, z))
        if (z.rfind(key, 0) == 0) {
            auto p = z.find_first_not_of(" \t:=\"", key.size());
            if (p == string::npos) break;
            z = z.substr(p);
            if (!z.empty() && z.back() == '"') z.pop_back();
            return z;
        }
    return "?";
}

string env(const char* n) {
    const char* v = std::getenv(n);
    return v ? v : "?";
}

string zeile(const string& name, const string& wert) {
    return "\033[1;36m" + name + "\033[0m: " + wert;
}

int main() {
    utsname u{};
    uname(&u);
    char host[256] = {0};
    gethostname(host, 255);

    long up = std::atol(feld("/proc/uptime", "").c_str());
    long total = std::atol(feld("/proc/meminfo", "MemTotal").c_str()) / 1024;
    long frei = std::atol(feld("/proc/meminfo", "MemAvailable").c_str()) / 1024;

    struct statvfs d{};
    statvfs("/", &d);
    double gb = d.f_frsize / 1073741824.0;
    int dg = d.f_blocks * gb, db = (d.f_blocks - d.f_bfree) * gb;

    string shell = env("SHELL");
    shell = shell.substr(shell.find_last_of('/') + 1);

    std::vector<string> info = {
        "\033[1;35m" + env("USER") + "\033[0m@\033[1;35m" + host + "\033[0m",
        "------------------------",
        zeile("OS", feld("/etc/os-release", "PRETTY_NAME")),
        zeile("Kernel", u.release),
        zeile("Uptime", std::to_string(up / 3600) + "h " + std::to_string(up / 60 % 60) + "m"),
        zeile("Pakete", cmd("pacman -Qq | wc -l")),
        zeile("Shell", shell),
        zeile("WM", env("XDG_CURRENT_DESKTOP")),
        zeile("Terminal", env("TERM")),
        zeile("CPU", feld("/proc/cpuinfo", "model name")),
        zeile("GPU", cmd("lspci | grep -Ei 'vga|3d' | cut -d: -f3")),
        zeile("RAM", std::to_string(total - frei) + " / " + std::to_string(total) + " MiB"),
        zeile("Disk", std::to_string(db) + " / " + std::to_string(dg) + " GiB"),
        "",
        "\033[41m   \033[42m   \033[43m   \033[44m   \033[45m   \033[46m   \033[47m   \033[0m"
    };

    const int W = 34, H = 17;
    const string zeichen = ".,-~:;=!*#$@";
    const int farben[] = {54, 55, 92, 93, 129, 135, 171, 177, 213, 219, 225, 231};

    winsize ws{};
    ioctl(1, TIOCGWINSZ, &ws);
    if (!isatty(1) || ws.ws_row < 25) return 0;
    pid_t eltern = getppid(), gruppe = getpgid(eltern);
    std::cout << "\033[2J\033[20;" << ws.ws_row << "r\033[20;1H" << std::flush;
    if (fork() != 0) return 0;
    std::signal(SIGINT, SIG_IGN);
    std::signal(SIGTTOU, SIG_IGN);

    for (double A = 1, B = 1; kill(eltern, 0) == 0; A += 0.07, B += 0.03) {
        usleep(60000);
        if (tcgetpgrp(1) != gruppe) continue;
        ioctl(1, TIOCGWINSZ, &ws);
        std::vector<int> bild(W * H, -1);
        std::vector<double> tiefe(W * H, 0);

        for (double t = 0; t < 6.28; t += 0.07)
            for (double p = 0; p < 6.28; p += 0.02) {
                double h = cos(t) + 2;
                double D = 1 / (sin(p) * h * sin(A) + sin(t) * cos(A) + 5);
                double q = sin(p) * h * cos(A) - sin(t) * sin(A);
                int x = W / 2 + 26 * D * (cos(p) * h * cos(B) - q * sin(B));
                int y = H / 2 + 13 * D * (cos(p) * h * sin(B) + q * cos(B));
                int L = 8 * ((sin(t) * sin(A) - sin(p) * cos(t) * cos(A)) * cos(B)
                        - sin(p) * cos(t) * sin(A) - sin(t) * cos(A)
                        - cos(p) * cos(t) * sin(B));
                if (x >= 0 && x < W && y >= 0 && y < H && D > tiefe[y * W + x]) {
                    tiefe[y * W + x] = D;
                    bild[y * W + x] = L > 0 ? L : 0;
                }
            }

        string out = "\0337\033[?7l\033[20;" + std::to_string(ws.ws_row) + "r\033[H\n";
        for (int y = 0; y < H; ++y) {
            out += "  ";
            for (int x = 0; x < W; ++x) {
                int L = bild[y * W + x];
                if (L < 0) out += ' ';
                else out += "\033[38;5;" + std::to_string(farben[L]) + "m" + zeichen[L];
            }
            out += "\033[0m   ";
            if (y >= 1 && y - 1 < (int)info.size()) out += info[y - 1];
            out += "\033[K\n";
        }
        out += "\0338\033[?7h";
        if (write(1, out.data(), out.size()) < 0) break;
    }

}