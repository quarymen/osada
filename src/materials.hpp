#pragma once
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include "texture.hpp"
#ifdef _WIN32
#include <SDL_video.h>
#endif

namespace ze {

struct Material {
    GLuint surface = 0;
    float metal = 0;
    float relief = 1;
    float variation = 0;
};

// One linear texture per material. RG encodes the tangent-space normal,
// B the roughness and A the ambient occlusion. The color map stays in sRGB.
inline Image surfaceFromColor(const Image& color, float roughness, float strength) {
    Image result;
    result.w = color.w;
    result.h = color.h;
    result.px.resize(color.px.size());
    auto height = [&](int x, int y) {
        size_t i = ((y + color.h) % color.h * color.w + (x + color.w) % color.w) * 4;
        return (color.px[i] + 2.f * color.px[i+1] + color.px[i+2]) / 1020.f;
    };
    for (int y=0; y<color.h; ++y) for (int x=0; x<color.w; ++x) {
        float h = height(x,y);
        float dx = height(x-1,y) - height(x+1,y);
        float dy = height(x,y-1) - height(x,y+1);
        auto* pixel = &result.px[(y*color.w+x)*4];
        pixel[0] = std::clamp(128.f + 127*dx*strength, 0.f, 255.f);
        pixel[1] = std::clamp(128.f + 127*dy*strength, 0.f, 255.f);
        pixel[2] = std::clamp(255.f*(roughness + .28f*(.4f-h)), 0.f, 255.f);
        pixel[3] = 255.f * std::clamp(.88f + .3f*h, 0.f, 1.f);
    }
    return result;
}

class MaterialShader {
    GLuint program = 0;
    GLint params = -1, fog = -1;
    GLuint shadowMap = 0, framebuffer = 0;
    GLint shadowEnabled = -1;
    static constexpr int shadowSize = 2048;

#ifdef _WIN32
    // opengl32.dll exports only OpenGL 1.1. Resolve newer functions once,
    // after SDL has made the game's GL context current.
    template<class T> static T proc(const char* name) {
        return reinterpret_cast<T>(SDL_GL_GetProcAddress(name));
    }
    PFNGLCREATESHADERPROC glCreateShader = proc<PFNGLCREATESHADERPROC>("glCreateShader");
    PFNGLSHADERSOURCEPROC glShaderSource = proc<PFNGLSHADERSOURCEPROC>("glShaderSource");
    PFNGLCOMPILESHADERPROC glCompileShader = proc<PFNGLCOMPILESHADERPROC>("glCompileShader");
    PFNGLGETSHADERIVPROC glGetShaderiv = proc<PFNGLGETSHADERIVPROC>("glGetShaderiv");
    PFNGLGETSHADERINFOLOGPROC glGetShaderInfoLog = proc<PFNGLGETSHADERINFOLOGPROC>("glGetShaderInfoLog");
    PFNGLDELETESHADERPROC glDeleteShader = proc<PFNGLDELETESHADERPROC>("glDeleteShader");
    PFNGLCREATEPROGRAMPROC glCreateProgram = proc<PFNGLCREATEPROGRAMPROC>("glCreateProgram");
    PFNGLATTACHSHADERPROC glAttachShader = proc<PFNGLATTACHSHADERPROC>("glAttachShader");
    PFNGLLINKPROGRAMPROC glLinkProgram = proc<PFNGLLINKPROGRAMPROC>("glLinkProgram");
    PFNGLGETPROGRAMIVPROC glGetProgramiv = proc<PFNGLGETPROGRAMIVPROC>("glGetProgramiv");
    PFNGLGETPROGRAMINFOLOGPROC glGetProgramInfoLog = proc<PFNGLGETPROGRAMINFOLOGPROC>("glGetProgramInfoLog");
    PFNGLDELETEPROGRAMPROC glDeleteProgram = proc<PFNGLDELETEPROGRAMPROC>("glDeleteProgram");
    PFNGLUSEPROGRAMPROC glUseProgram = proc<PFNGLUSEPROGRAMPROC>("glUseProgram");
    PFNGLGETUNIFORMLOCATIONPROC glGetUniformLocation = proc<PFNGLGETUNIFORMLOCATIONPROC>("glGetUniformLocation");
    PFNGLUNIFORM1IPROC glUniform1i = proc<PFNGLUNIFORM1IPROC>("glUniform1i");
    PFNGLUNIFORM3FPROC glUniform3f = proc<PFNGLUNIFORM3FPROC>("glUniform3f");
    PFNGLACTIVETEXTUREPROC glActiveTexture = proc<PFNGLACTIVETEXTUREPROC>("glActiveTexture");
    PFNGLGENFRAMEBUFFERSPROC glGenFramebuffers = proc<PFNGLGENFRAMEBUFFERSPROC>("glGenFramebuffers");
    PFNGLBINDFRAMEBUFFERPROC glBindFramebuffer = proc<PFNGLBINDFRAMEBUFFERPROC>("glBindFramebuffer");
    PFNGLFRAMEBUFFERTEXTURE2DPROC glFramebufferTexture2D = proc<PFNGLFRAMEBUFFERTEXTURE2DPROC>("glFramebufferTexture2D");
    PFNGLCHECKFRAMEBUFFERSTATUSPROC glCheckFramebufferStatus = proc<PFNGLCHECKFRAMEBUFFERSTATUSPROC>("glCheckFramebufferStatus");
    PFNGLDELETEFRAMEBUFFERSPROC glDeleteFramebuffers = proc<PFNGLDELETEFRAMEBUFFERSPROC>("glDeleteFramebuffers");
#endif

    GLuint compile(GLenum type, const char* source) {
        GLuint shader = glCreateShader(type);
        glShaderSource(shader, 1, &source, nullptr);
        glCompileShader(shader);
        GLint ok = 0;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
        if (ok) return shader;
        char log[2048]{};
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        std::fprintf(stderr, "Material shader: %s\n", log);
        glDeleteShader(shader);
        return 0;
    }

public:
    bool init() {
        if (program) return true;
        if (std::getenv("ZE_NO_PBR")) return false;
#ifdef _WIN32
        if (!glCreateShader || !glShaderSource || !glCompileShader || !glGetShaderiv ||
            !glGetShaderInfoLog || !glDeleteShader || !glCreateProgram || !glAttachShader ||
            !glLinkProgram || !glGetProgramiv || !glGetProgramInfoLog || !glDeleteProgram ||
            !glUseProgram || !glGetUniformLocation || !glUniform1i || !glUniform3f ||
            !glActiveTexture) return false;
#endif
        const char* vertex = R"GLSL(#version 120
varying vec3 position;
varying vec3 normal;
varying vec2 uv;
varying vec3 lightPosition;
void main() {
    position = (gl_ModelViewMatrix * gl_Vertex).xyz;
    normal = gl_NormalMatrix * gl_Normal;
    uv = gl_MultiTexCoord0.xy;
    lightPosition = (gl_TextureMatrix[2] * gl_Vertex).xyz;
    gl_Position = ftransform();
}
)GLSL";
        const char* fragment = R"GLSL(#version 120
uniform sampler2D albedoMap;
uniform sampler2D surfaceMap;
uniform sampler2DShadow shadowMap;
uniform bool useShadow;
uniform vec3 material;
uniform bool fogEnabled;
varying vec3 position;
varying vec3 normal;
varying vec2 uv;
varying vec3 lightPosition;

float visibility() {
    vec3 p = lightPosition*.5+.5;
    if (!useShadow || min(p.x,p.y)<.002 || max(p.x,p.y)>.998) return 1.0;
    vec2 delta = vec2(.65/2048.0,0.0);
    p.z -= .00023;
    float light = shadow2D(shadowMap,p+delta.xyy).r + shadow2D(shadowMap,p-delta.xyy).r
                + shadow2D(shadowMap,p+delta.yxy).r + shadow2D(shadowMap,p-delta.yxy).r;
    return light*.25;
}

vec3 mappedNormal(vec3 N, vec2 xy) {
    // Reconstruct the tangent frame from each face's UVs, including mirrored
    // faces. This keeps the existing mesh layout and animated transforms.
    vec3 dp1 = dFdx(position), dp2 = dFdy(position);
    vec2 dt1 = dFdx(uv), dt2 = dFdy(uv);
    vec3 t = cross(dp2,N)*dt1.x + cross(N,dp1)*dt2.x;
    vec3 b = cross(dp2,N)*dt1.y + cross(N,dp1)*dt2.y;
    float scale = inversesqrt(max(max(dot(t,t),dot(b,b)),1e-12));
    return normalize(N*sqrt(max(1.0-dot(xy,xy),.04)) + (t*xy.x+b*xy.y)*scale);
}

vec3 reflectance(vec3 N, vec3 V, vec3 L, vec3 base, vec3 f0, float roughness) {
    vec3 H = normalize(L+V);
    float nl = max(dot(N,L),0.0), nv = max(dot(N,V),.001);
    float nh = max(dot(N,H),0.0), vh = max(dot(V,H),0.0);
    float a = roughness*roughness, a2 = a*a;
    float d = nh*nh*(a2-1.0)+1.0;
    float distribution = a2 / max(d*d,.0001);
    float k = (roughness+1.0)*(roughness+1.0)*.125;
    float geometry = 1.0 / ((nv*(1.0-k)+k)*(nl*(1.0-k)+k));
    vec3 fresnel = f0 + (1.0-f0)*pow(1.0-vh,5.0);
    vec3 diffuse = (1.0-fresnel)*base*(1.0-material.x);
    return nl*(diffuse + fresnel*distribution*geometry*.25);
}

void main() {
    vec4 color = texture2D(albedoMap,uv);
    vec4 packedMap = texture2D(surfaceMap,uv);
    vec3 base = pow(color.rgb,vec3(2.2));
    vec3 N = mappedNormal(normalize(normal), (packedMap.rg*2.0-1.0)*material.y);
    vec3 V = normalize(-position);
    float roughness = clamp(packedMap.b,.21,1.0);
    // Break up long repeats of the same dirt and grass tiles, retaining
    // the detail in the original color map at walking distance.
    if (material.z>0.0) {
        vec3 broad = texture2D(albedoMap,uv*.113+vec2(.13,.21)).rgb;
        base *= 1.0 + material.z*(broad.g-.38);
    }
    vec3 f0 = mix(vec3(.04),base,material.x);
    vec3 sun = normalize(gl_LightSource[0].position.xyz);
    vec3 fill = normalize(gl_LightSource[1].position.xyz);
    float occlusion = packedMap.a;
    vec3 ambient = base * gl_FrontMaterial.ambient.rgb * vec3(.19,.21,.24);
    ambient += f0 * (.18 - .09*roughness);
    float daylight = visibility();
    vec3 lighting = reflectance(N,V,sun,base,f0,roughness)*vec3(.85,.76,.61)*daylight
                  + reflectance(N,V,fill,base,f0,roughness)*vec3(.14,.17,.22);
    vec3 linear = (ambient*occlusion + lighting*mix(.52,1.0,occlusion))
                  * gl_FrontMaterial.diffuse.rgb;
    vec3 result = pow(max(linear,vec3(0.0)),vec3(1.0/2.2));
    if (fogEnabled) {
        float distance = gl_Fog.density * length(position);
        result = mix(gl_Fog.color.rgb, result, exp(-distance*distance));
    }
    gl_FragColor = vec4(result,color.a);
}
)GLSL";
        GLuint vs = compile(GL_VERTEX_SHADER, vertex);
        GLuint fs = compile(GL_FRAGMENT_SHADER, fragment);
        if (vs && fs) {
            program = glCreateProgram();
            glAttachShader(program, vs);
            glAttachShader(program, fs);
            glLinkProgram(program);
        }
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        if (!program) return false;
        GLint ok = 0;
        glGetProgramiv(program, GL_LINK_STATUS, &ok);
        if (!ok) {
            char log[2048]{};
            glGetProgramInfoLog(program, sizeof(log), nullptr, log);
            std::fprintf(stderr, "Material program: %s\n", log);
            release();
            return false;
        }
        glUseProgram(program);
        glUniform1i(glGetUniformLocation(program, "albedoMap"), 0);
        glUniform1i(glGetUniformLocation(program, "surfaceMap"), 1);
        glUniform1i(glGetUniformLocation(program, "shadowMap"), 2);
        shadowEnabled = glGetUniformLocation(program, "useShadow");
        params = glGetUniformLocation(program, "material");
        fog = glGetUniformLocation(program, "fogEnabled");
        glUseProgram(0);
        return true;
    }

    bool beginShadowMap(const Mat4& light) {
        if (!program) return false;
#ifdef _WIN32
        if (!glGenFramebuffers || !glBindFramebuffer || !glFramebufferTexture2D ||
            !glCheckFramebufferStatus || !glDeleteFramebuffers) return false;
#endif
        if (!framebuffer) {
            glGenTextures(1,&shadowMap);
            glBindTexture(GL_TEXTURE_2D,shadowMap);
            glTexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,shadowSize,shadowSize,0,
                         GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,nullptr);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_COMPARE_MODE,GL_COMPARE_R_TO_TEXTURE);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_COMPARE_FUNC,GL_LEQUAL);
            glBindTexture(GL_TEXTURE_2D,0);
            glGenFramebuffers(1,&framebuffer);
            glBindFramebuffer(GL_FRAMEBUFFER,framebuffer);
            glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,shadowMap,0);
            glDrawBuffer(GL_NONE);
            glReadBuffer(GL_NONE);
            if (glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE) {
                glBindFramebuffer(GL_FRAMEBUFFER,0);
                glDeleteFramebuffers(1,&framebuffer);
                glDeleteTextures(1,&shadowMap);
                framebuffer=shadowMap=0;
                return false;
            }
        } else glBindFramebuffer(GL_FRAMEBUFFER,framebuffer);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D,0);
        glMatrixMode(GL_TEXTURE);
        glLoadIdentity();
        glOrtho(-82,82,-82,82,1,190);
        glMultMatrixf(light.m);
        glActiveTexture(GL_TEXTURE0);
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        glOrtho(-82,82,-82,82,1,190);
        glMatrixMode(GL_MODELVIEW);
        glLoadMatrixf(light.m);
        glViewport(0,0,shadowSize,shadowSize);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glClear(GL_DEPTH_BUFFER_BIT);
        glDisable(GL_CULL_FACE);
        glDisable(GL_LIGHTING);
        glDisable(GL_TEXTURE_2D);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(1.5f,3.f);
        return true;
    }

    void endShadowMap() {
        glDisable(GL_POLYGON_OFFSET_FILL);
        glBindFramebuffer(GL_FRAMEBUFFER,0);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D,shadowMap);
        glActiveTexture(GL_TEXTURE0);
    }

    void begin(bool useFog, bool staticWorld=false) const {
        if (!program) return;
        glUseProgram(program);
        glUniform1i(fog, useFog);
        glUniform1i(shadowEnabled, staticWorld && shadowMap);
    }
    void bind(GLuint color, const Material& material) const {
        glBindTexture(GL_TEXTURE_2D, color);
        if (!program) return;
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, material.surface);
        glActiveTexture(GL_TEXTURE0);
        glUniform3f(params, material.metal, material.relief, material.variation);
    }
    void end() const {
        if (program) glUseProgram(0);
    }
    void release() {
        if (framebuffer) glDeleteFramebuffers(1,&framebuffer);
        if (shadowMap) glDeleteTextures(1,&shadowMap);
        framebuffer=shadowMap=0;
        if (program) glDeleteProgram(program);
        program = 0;
    }
};

} // namespace ze
