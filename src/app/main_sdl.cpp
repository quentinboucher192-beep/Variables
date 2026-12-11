// Lanceur Linux (SDL2 + OpenGL 3) : sert au développement et aux tests ; l'exécutable livré est celui de Windows.
#include <SDL.h>
#include <SDL_opengl.h>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <vector>
#include "app.h"
#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_sdl2.h"
#include "platform.h"

static SDL_Window* g_window = nullptr;
static std::vector<std::string> g_dropped;

namespace plat {

bool hasNativeDialogs() {
    return std::getenv("XSY_ZENITY") && std::system("command -v zenity >/dev/null 2>&1") == 0;
}

static std::string runCapture(const std::string& cmd) {
    std::string out;
    FILE* p = popen(cmd.c_str(), "r");
    if (!p) return out;
    char buf[1024];
    while (fgets(buf, sizeof buf, p)) out += buf;
    pclose(p);
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
    return out;
}

std::string openFileDialog(FileKind) { return runCapture("zenity --file-selection 2>/dev/null"); }
std::string saveFileDialog(const std::string& s, FileKind) { return runCapture("zenity --file-selection --save --confirm-overwrite --filename='" + s + "' 2>/dev/null"); }

bool readFile(const std::string& path, std::string& out, std::string& err) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { err = "introuvable ou illisible : " + path; return false; }
    std::stringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

bool writeFileAtomic(const std::string& path, const std::string& data, std::string& err) {
    std::string tmp = path + ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) { err = "écriture impossible : " + path; return false; }
        f.write(data.data(), (std::streamsize)data.size());
        if (!f) { err = "écriture interrompue : " + path; return false; }
    }
    if (std::rename(tmp.c_str(), path.c_str()) != 0) { err = "renommage impossible : " + path; std::remove(tmp.c_str()); return false; }
    return true;
}

std::string configDir() {
    const char* home = std::getenv("HOME");
    std::string d = std::string(home ? home : ".") + "/.config/xsystudio";
    mkdir((std::string(home ? home : ".") + "/.config").c_str(), 0755);
    mkdir(d.c_str(), 0755);
    return d;
}

std::vector<std::string> takeDroppedFiles() {
    auto v = g_dropped;
    g_dropped.clear();
    return v;
}

void setWindowTitle(const std::string& t) { if (g_window) SDL_SetWindowTitle(g_window, t.c_str()); }

std::string fileName(const std::string& p) {
    size_t s = p.find_last_of("/\\");
    return s == std::string::npos ? p : p.substr(s + 1);
}

} // namespace plat

int main(int argc, char** argv) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) { std::fprintf(stderr, "SDL : %s\n", SDL_GetError()); return 1; }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    int w = 1500, h = 900;
    if (const char* sz = std::getenv("XSY_SIZE")) std::sscanf(sz, "%dx%d", &w, &h);
    g_window = SDL_CreateWindow("XSY Studio", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
    SDL_GLContext gl = SDL_GL_CreateContext(g_window);
    SDL_GL_MakeCurrent(g_window, gl);
    SDL_GL_SetSwapInterval(1);
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui_ImplSDL2_InitForOpenGL(g_window, gl);
    ImGui_ImplOpenGL3_Init("#version 130");
    float scale = 1.0f;
    if (const char* s = std::getenv("XSY_SCALE")) scale = (float)std::atof(s);
    app::init(scale);
    if (argc > 1) app::openPath(argv[1]);
    bool running = true;
    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            ImGui_ImplSDL2_ProcessEvent(&e);
            if (e.type == SDL_QUIT || (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_CLOSE)) {
                if (app::requestQuit()) running = false;
            }
            if (e.type == SDL_DROPFILE) { g_dropped.push_back(e.drop.file); SDL_free(e.drop.file); }
        }
        if (app::quitConfirmed()) running = false;
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();
        app::frame();
        ImGui::Render();
        app::afterRender();
        int dw, dh;
        SDL_GL_GetDrawableSize(g_window, &dw, &dh);
        glViewport(0, 0, dw, dh);
        glClearColor(0.765f, 0.776f, 0.788f, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        SDL_GL_SwapWindow(g_window);
    }
    app::shutdown();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    SDL_GL_DeleteContext(gl);
    SDL_DestroyWindow(g_window);
    SDL_Quit();
    return 0;
}
