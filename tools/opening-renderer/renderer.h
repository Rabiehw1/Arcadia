// SPDX-License-Identifier: MIT
// Offscreen worker only. Never bind or borrow the game's graphics context.
#pragma once
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <vector>
#include <cstdint>
#include <cstring>
#include <chrono>
#include <cstdlib>

namespace arcadia_intro {
struct Layer { const char* name; int w, h, channels; };
struct Scene { const char* name; const char* code; const Layer* layers; int count; };

class Renderer {
    using U = unsigned;
    using I = int;
    using Clock = std::chrono::steady_clock;
    HWND window = nullptr;
    HDC dc = nullptr;
    HGLRC context = nullptr;
    HMODULE library = nullptr;
    HMODULE gdi = nullptr;
    HGLRC (WINAPI *create)(HDC) = nullptr;
    BOOL (WINAPI *destroy)(HGLRC) = nullptr;
    BOOL (WINAPI *bind)(HDC,HGLRC) = nullptr;
    PROC (WINAPI *address)(LPCSTR) = nullptr;
    struct Program { U id = 0, textures[8]{}; int time = -1, count = 0; };
    Program programs[2];
    int current = -1, w = 0, h = 0;

#define ARC_FUNCTIONS(X) \
    X(U, CreateShader, U) X(void, ShaderSource, U,I,const char**,const I*) \
    X(void, CompileShader,U) X(void, GetShaderiv,U,U,I*) X(void, DeleteShader,U) \
    X(U, CreateProgram,void) X(void, AttachShader,U,U) X(void, LinkProgram,U) \
    X(void, GetProgramiv,U,U,I*) X(void, UseProgram,U) X(I, GetUniformLocation,U,const char*) \
    X(void, Uniform1i,I,I) X(void, Uniform1f,I,float) X(void, GenTextures,I,U*) \
    X(void, ActiveTexture,U) X(void, BindTexture,U,U) X(void, TexParameteri,U,U,I) \
    X(void, TexImage2D,U,I,I,I,I,I,U,U,const void*) X(void, PixelStorei,U,I) \
    X(void, GenFramebuffers,I,U*) X(void, BindFramebuffer,U,U) \
    X(void, FramebufferTexture2D,U,U,U,U,I) X(U,CheckFramebufferStatus,U) \
    X(void, GenVertexArrays,I,U*) X(void, BindVertexArray,U) X(void, Viewport,I,I,I,I) \
    X(void, DrawArrays,U,I,I) X(void, ReadPixels,I,I,I,I,U,U,void*) X(U,GetError,void)
#define ARC_DECLARE(R,F,...) R (APIENTRY *F)(__VA_ARGS__) = nullptr;
    ARC_FUNCTIONS(ARC_DECLARE)
#undef ARC_DECLARE

    template<class T> bool resolve(T& fn, const char* name, HMODULE lib) {
        auto p = GetProcAddress(lib, name);
        if (!p && address) p = address(name);
        auto id = reinterpret_cast<std::uintptr_t>(p);
        if (id <= 3 || id == ~std::uintptr_t(0)) return false;
        std::memcpy(&fn,&p,sizeof(fn));
        return true;
    }
    bool initialize() {
        library = LoadLibraryExW(L"opengl32.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        gdi = LoadLibraryExW(L"gdi32.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        decltype(&ChoosePixelFormat) choose{};
        decltype(&SetPixelFormat) set{};
        if (!library || !gdi || !resolve(choose,"ChoosePixelFormat",gdi) ||
            !resolve(set,"SetPixelFormat",gdi) || !resolve(create,"wglCreateContext",library) ||
            !resolve(destroy,"wglDeleteContext",library) || !resolve(bind,"wglMakeCurrent",library) ||
            !resolve(address,"wglGetProcAddress",library)) return false;
        window = CreateWindowExW(0,L"STATIC",L"",WS_POPUP,0,0,1,1,nullptr,nullptr,nullptr,nullptr);
        if (!window || !(dc=GetDC(window))) return false;
        PIXELFORMATDESCRIPTOR fmt{};
        fmt.nSize=sizeof(fmt); fmt.nVersion=1;
        fmt.dwFlags=PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL;
        fmt.iPixelType=PFD_TYPE_RGBA; fmt.cColorBits=32;
        int index=choose(dc,&fmt);
        if (!index || !set(dc,index,&fmt) || !(context=create(dc)) || !bind(dc,context)) return false;
#define ARC_LOAD(R,F,...) if (!resolve(F,"gl" #F,library)) return false;
        ARC_FUNCTIONS(ARC_LOAD)
#undef ARC_LOAD
#undef ARC_FUNCTIONS
        U vao=0, fbo=0, target=0;
        GenVertexArrays(1,&vao); BindVertexArray(vao);
        GenFramebuffers(1,&fbo); BindFramebuffer(0x8D40,fbo);
        GenTextures(1,&target); BindTexture(0x0DE1,target);
        TexImage2D(0x0DE1,0,0x8058,w,h,0,0x1908,0x1401,nullptr);
        FramebufferTexture2D(0x8D40,0x8CE0,0x0DE1,target,0);
        Viewport(0,0,w,h);
        PixelStorei(0x0CF5,1);
        return CheckFramebufferStatus(0x8D40)==0x8CD5 && !GetError();
    }
    bool attach(U id,U type,const char* code) {
        U shader=CreateShader(type);
        ShaderSource(shader,1,&code,nullptr); CompileShader(shader);
        I ok=0;
        GetShaderiv(shader,0x8B81,&ok);
        if (ok) AttachShader(id,shader);
        DeleteShader(shader);
        return ok!=0;
    }
    bool prepare(Program& p,const Scene& scene,const std::filesystem::path& root) {
        p.id=CreateProgram();
        if (!attach(p.id,0x8B31,"#version 330\nout vec2 uv; void main(){uv=vec2((gl_VertexID<<1)&2,gl_VertexID&2);gl_Position=vec4(uv*2.-1.,0.,1.);}") ||
            !attach(p.id,0x8B30,scene.code)) return false;
        LinkProgram(p.id);
        I ok=0;
        GetProgramiv(p.id,0x8B82,&ok);
        if (!ok || scene.count>8) return false;
        UseProgram(p.id); p.time=GetUniformLocation(p.id,"uTime");
        p.count=scene.count;
        if (!p.count) return p.time>=0;
        std::ifstream file(root/scene.name,std::ios::binary);
        if (!file) return false;
        GenTextures(p.count,p.textures);
        for (int i=0;i<p.count;++i) {
            auto layer=scene.layers[i];
            std::vector<unsigned char> data(size_t(layer.w)*layer.h*layer.channels);
            if (!file.read(reinterpret_cast<char*>(data.data()),data.size())) return false;
            ActiveTexture(0x84C0+i); BindTexture(0x0DE1,p.textures[i]);
            TexParameteri(0x0DE1,0x2801,0x2601); TexParameteri(0x0DE1,0x2800,0x2601);
            TexParameteri(0x0DE1,0x2802,0x812F); TexParameteri(0x0DE1,0x2803,0x812F);
            const U formats[]={0,0x1903,0x8227,0x1907,0x1908};
            U fmt=formats[layer.channels];
            TexImage2D(0x0DE1,0,fmt,layer.w,layer.h,0,fmt,0x1401,data.data());
            Uniform1i(GetUniformLocation(p.id,layer.name),i);
        }
        return file.peek()==EOF && !GetError() && p.time>=0;
    }
public:
    Renderer()=default;
    Renderer(const Renderer&)=delete;
    Renderer& operator=(const Renderer&)=delete;
    ~Renderer() {
        if (context) { bind(nullptr,nullptr); destroy(context); }
        if (dc) ReleaseDC(window,dc);
        if (window) DestroyWindow(window);
        if (library) FreeLibrary(library);
        if (gdi) FreeLibrary(gdi);
    }
    bool draw(int frame,void* pixels,bool bgra=false) {
        const int index=frame>=120;
        const Program& p=programs[index];
        if (index!=current) {
            UseProgram(p.id);
            for (int i=0;i<p.count;++i) {
                ActiveTexture(0x84C0+i);
                BindTexture(0x0DE1,p.textures[i]);
            }
            current=index;
        }
        Uniform1f(p.time,float(frame-index*120)/30.f);
        DrawArrays(4,0,3);
        ReadPixels(0,0,w,h,bgra?0x80E1:0x1908,0x1401,pixels);
        return !GetError();
    }
    bool start(const std::filesystem::path& movie,const Scene& first,const Scene* second,
               int width=1280,int height=720) {
        // The launcher supplies a path to the existing movie. Only data textures
        // come from that folder. All executable shaders are built into the host.
        if (GetEnvironmentVariableW(L"ARCADIA_FORCE_VIDEO",nullptr,0)) return false;
        auto root=movie.parent_path()/"renderer";
        w=width; h=height;
        if (!initialize() || !prepare(programs[0],first,root) ||
            (second && !prepare(programs[1],*second,root))) return false;
        // Warm both programs before audio starts. Reject slow readback or a
        // software driver rather than letting presentation drift behind sound.
        std::vector<unsigned char> test(size_t(w)*h*4);
        for (int f : {30,165}) {
            if (f>=120 && !second) break;
            if (!draw(f,test.data())) return false;
            auto begin=Clock::now();
            if (!draw(f+1,test.data()) || Clock::now()-begin>std::chrono::milliseconds(25)) return false;
        }
        OutputDebugStringW(L"Arcadia Power On: real-time renderer active\n");
        return true;
    }
};
} // namespace arcadia_intro
