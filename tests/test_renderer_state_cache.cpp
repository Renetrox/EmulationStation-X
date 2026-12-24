// Linux standalone integration test. Link the actual renderer with SDL and
// GL/GLES. GNU ld wrappers count calls while forwarding to the real driver.
#include "renderers/Renderer.h"
#include "math/Transform4x4f.h"
#include "Log.h"
#include <SDL.h>
#if defined(USE_OPENGLES_20)
#include <SDL_opengles2.h>
#else
#include <SDL_opengl.h>
#endif

#include <cassert>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace
{
    SDL_Window* window = nullptr;
    const int width = 64, height = 48;
    struct Counts
    {
        unsigned int bind = 0, blend = 0, matrix = 0, attrib = 0, draw = 0, buffer = 0;
    } calls;
}

namespace Renderer
{
    SDL_Window* getSDLWindow() { return window; }
    int getWindowHeight() { return height; }
}

// The standalone test has no application logger.
Log::~Log() { std::cerr << os.str() << '\n'; }
std::ostringstream& Log::get(LogLevel) { return os; }
LogLevel Log::getReportingLevel() { return LogWarning; }

extern "C" {
    SDL_GLContext __real_SDL_GL_CreateContext(SDL_Window*);
    SDL_GLContext __wrap_SDL_GL_CreateContext(SDL_Window* w)
    {
        SDL_GLContext context = __real_SDL_GL_CreateContext(w);
        // SDL's offscreen driver may leave GL_INVALID_ENUM queued when
        // Mesa is forced to report GL 2.1, before our renderer executes a
        // single GL call. Drain and report SDL's errors here only, leaving
        // every subsequent renderer GL error visible to checkNoError().
        if (context)
        {
            GLenum error;
            while ((error = glGetError()) != GL_NO_ERROR)
                std::cerr << "SDL context creation left GL error: " << error << '\n';
        }
        return context;
    }

    void __real_glBindTexture(GLenum, GLuint);
    void __wrap_glBindTexture(GLenum target, GLuint texture)
    {
        ++calls.bind;
        __real_glBindTexture(target, texture);
    }

    void __real_glBlendFunc(GLenum, GLenum);
    void __wrap_glBlendFunc(GLenum src, GLenum dst)
    {
        ++calls.blend;
        __real_glBlendFunc(src, dst);
    }

    void __real_glDrawArrays(GLenum, GLint, GLsizei);
    void __wrap_glDrawArrays(GLenum mode, GLint first, GLsizei count)
    {
        ++calls.draw;
        __real_glDrawArrays(mode, first, count);
    }

#if defined(USE_OPENGLES_20)
    void __real_glVertexAttribPointer(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*);
    void __wrap_glVertexAttribPointer(GLuint index, GLint size, GLenum type,
        GLboolean normalized, GLsizei stride, const void* pointer)
    {
        ++calls.attrib;
        __real_glVertexAttribPointer(index, size, type, normalized, stride, pointer);
    }

    void __real_glUniformMatrix4fv(GLint, GLsizei, GLboolean, const GLfloat*);
    void __wrap_glUniformMatrix4fv(GLint loc, GLsizei count, GLboolean transpose, const GLfloat* matrix)
    {
        ++calls.matrix;
        __real_glUniformMatrix4fv(loc, count, transpose, matrix);
    }

    void __real_glBufferData(GLenum, GLsizeiptr, const void*, GLenum);
    void __wrap_glBufferData(GLenum target, GLsizeiptr size, const void* data, GLenum usage)
    {
        ++calls.buffer;
        __real_glBufferData(target, size, data, usage);
    }
#else
    void __real_glLoadMatrixf(const GLfloat*);
    void __wrap_glLoadMatrixf(const GLfloat* matrix)
    {
        ++calls.matrix;
        __real_glLoadMatrixf(matrix);
    }
#endif
}

static void drawQuad(float x, float y, float w, float h, unsigned int color,
    Renderer::Blend::Factor src = Renderer::Blend::SRC_ALPHA,
    Renderer::Blend::Factor dst = Renderer::Blend::ONE_MINUS_SRC_ALPHA)
{
    const auto c = Renderer::convertColor(color);
    const Renderer::Vertex verts[] = {
        {{x, y}, {0, 0}, c}, {{x, y+h}, {0, 1}, c},
        {{x+w, y}, {1, 0}, c}, {{x+w, y+h}, {1, 1}, c}
    };
    Renderer::drawTriangleStrips(verts, 4, src, dst);
}

static void checkNoError()
{
    const auto error = glGetError();
    if (error != GL_NO_ERROR)
    {
        std::cerr << "Unexpected GL error: " << error << '\n';
        std::abort();
    }
}

struct Result
{
    std::vector<unsigned char> pixels;
    Counts counts;
};

static Result scene(bool cache)
{
    SDL_setenv("ESX_DISABLE_RENDER_STATE_CACHE", cache ? "0" : "1", 1);
    Renderer::setupWindow();
    window = SDL_CreateWindow("renderer-cache-test", SDL_WINDOWPOS_UNDEFINED,
        SDL_WINDOWPOS_UNDEFINED, width, height, Renderer::getWindowFlags() | SDL_WINDOW_HIDDEN);
    if (!window)
    {
        std::cerr << SDL_GetError() << '\n';
        std::abort();
    }

    calls = Counts();
    Renderer::createContext();
    if (!SDL_GL_GetCurrentContext())
    {
        std::cerr << SDL_GetError() << '\n';
        std::abort();
    }
    std::cout << "GL: " << glGetString(GL_VERSION) << ", " << glGetString(GL_RENDERER) << '\n';
    checkNoError();

    auto projection = Transform4x4f::Identity();
    projection.orthoProjection(0, width, height, 0, -1, 1);
    const auto identity = Transform4x4f::Identity();
    Renderer::setViewport({0, 0, width, height});
    Renderer::setProjection(projection);
    Renderer::setMatrix(identity);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    const unsigned char texels[] = {
        255,0,0,255, 0,255,0,255, 0,0,255,255, 255,255,0,255
    };
    const unsigned char alpha[] = {0,128,255,200};
    auto tex = Renderer::createTexture(Renderer::Texture::RGBA, false, false, 2, 2, texels);
    auto glyph = Renderer::createTexture(Renderer::Texture::ALPHA, false, false, 2, 2, alpha);

    // A realistic run of consecutive quads sharing the same texture, blend
    // and transform. Repeated projection calls must not change pixels.
    for (int i = 0; i < 12; ++i)
    {
        Renderer::setProjection(projection);
        Renderer::setMatrix(identity);
        Renderer::bindTexture(tex);
        drawQuad((i % 6) * 8, (i / 6) * 8, 8, 8, 0xffffffff);
    }
    checkNoError();

    // A glyph atlas update must still leave white bound. A later request for
    // the atlas cannot be skipped because updateTexture changed the binding.
    Renderer::bindTexture(0);
    GLint white = 0, bound = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &white);
    Renderer::bindTexture(glyph);
    const unsigned char newAlpha = 255;
    Renderer::updateTexture(glyph, Renderer::Texture::ALPHA, 0, 0, 1, 1, &newAlpha);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    assert(bound == white && white != 0);
    Renderer::bindTexture(glyph);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    assert(bound == static_cast<GLint>(glyph));
    drawQuad(0, 16, 16, 8, 0xff00ffff);

    // Changes to blend, rounded model and projection must reach the driver.
    auto translated = identity;
    translated.translate({3.5f, 2.0f, 0.0f});
    Renderer::setMatrix(translated);
    Renderer::setMatrix(translated);
    Renderer::bindTexture(0);
    drawQuad(17, 16, 10, 8, 0x00ff0080, Renderer::Blend::ONE, Renderer::Blend::ZERO);
    drawQuad(20, 17, 10, 8, 0xff000080);
    Renderer::setMatrix(identity);
    auto zoom = projection;
    zoom.scale({0.8f, 0.8f, 1.0f});
    Renderer::setProjection(zoom);
    drawQuad(32, 16, 8, 8, 0x0000ffff);
    Renderer::setProjection(projection);

    Renderer::setScissor({0, 32, 24, 16});
    drawQuad(0, 30, 40, 18, 0xff8000ff);
    Renderer::setScissor({0, 0, 0, 0});

    // Exercise GL_LINES after triangle strips with the same GLES VBO layout.
    const Renderer::Vertex line[] = {
        {{30, 40}, {0, 0}, Renderer::convertColor(0xffffffff)},
        {{60, 40}, {0, 0}, Renderer::convertColor(0xffffffff)}
    };
    Renderer::drawLines(line, 2);

    // Delete the bound texture, then create another one (drivers can reuse
    // names). Both first binding and any later repeated binding remain valid.
    Renderer::bindTexture(tex);
    Renderer::destroyTexture(tex);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    assert(bound == 0);
    const unsigned char replacement[] = {255, 20, 200, 255};
    tex = Renderer::createTexture(Renderer::Texture::RGBA, false, false, 1, 1, replacement);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    assert(bound == static_cast<GLint>(tex));
    Renderer::bindTexture(tex);
    Renderer::bindTexture(tex);
    drawQuad(52, 0, 12, 12, 0xffffffff);

    Result result;
    result.pixels.resize(width * height * 4);
    glFinish();
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, result.pixels.data());
    checkNoError();
    // Ensure the rendered output is not an empty framebuffer.
    size_t colored = 0;
    for (size_t i = 0; i < result.pixels.size(); i += 4)
        if (result.pixels[i] || result.pixels[i+1] || result.pixels[i+2])
            ++colored;
    assert(colored > 500);

    Renderer::destroyTexture(tex);
    Renderer::destroyTexture(glyph);
    checkNoError();

    result.counts = calls;
    Renderer::destroyContext();
    SDL_DestroyWindow(window);
    window = nullptr;
    return result;
}

int main()
{
    if (SDL_Init(SDL_INIT_VIDEO) != 0)
    {
        std::cerr << SDL_GetError() << '\n';
        return 1;
    }
    auto before = scene(false);
    auto after = scene(true);
    auto restarted = scene(true);
    SDL_Quit();

    const auto& a = before.counts;
    const auto& b = after.counts;
    assert(before.pixels == after.pixels && after.pixels == restarted.pixels);
    assert(a.draw == b.draw && a.buffer == b.buffer);
    assert(b.bind < a.bind && b.blend < a.blend && b.matrix < a.matrix);
#if defined(USE_OPENGLES_20)
    assert(b.attrib == 3 && a.attrib == a.draw * 3);
    assert(b.buffer == b.draw);
#endif
    assert(b.bind == restarted.counts.bind && b.blend == restarted.counts.blend &&
        b.matrix == restarted.counts.matrix && b.attrib == restarted.counts.attrib &&
        b.draw == restarted.counts.draw);

    std::cout << "Calls without/with cache: bind " << a.bind << "/" << b.bind
        << ", blend " << a.blend << "/" << b.blend
        << ", matrix " << a.matrix << "/" << b.matrix
        << ", attrib " << a.attrib << "/" << b.attrib
        << ", draw " << a.draw << "/" << b.draw
        << ", buffer " << a.buffer << "/" << b.buffer << '\n';
    std::cout << "Framebuffer byte-for-byte equality and context recreation passed\n";
}
