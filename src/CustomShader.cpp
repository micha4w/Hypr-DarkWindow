#include "CustomShader.h"

#include <ranges>

#include "DarkWindow.h"

static void replaceIdentifier(std::string& str, const std::string_view& from, const std::string_view& to)
{
    size_t pos = 0;
    while ((pos = str.find(from, pos)) != std::string::npos)
    {
        static const auto isIdentifierChar = [](char c) { return std::isalnum(c) || c == '_'; };

        bool borderStart = pos == 0 || !isIdentifierChar(str[pos - 1]);
        bool borderEnd = pos + from.size() >= str.size() || !isIdentifierChar(str[pos + from.size()]);

        if (borderStart && borderEnd)
        {
            str.replace(pos, from.size(), to);
            pos += to.size();
        }
        else
        {
            pos += from.size();
        }
    }
};


void SpecialVariables::PrimeUniforms(const SP<CShader>& shader)
{
    UniformLocations[(uint8_t) Time] = glGetUniformLocation(shader->program(), "x_Time");
    UniformLocations[(uint8_t) FadeIn] = glGetUniformLocation(shader->program(), "x_FadeIn");
    UniformLocations[(uint8_t) FadeOut] = glGetUniformLocation(shader->program(), "x_FadeOut");
    UniformLocations[(uint8_t) CursorPos] = glGetUniformLocation(shader->program(), "x_CursorPos");
    UniformLocations[(uint8_t) WindowSize] = glGetUniformLocation(shader->program(), "x_WindowSize");
    UniformLocations[(uint8_t) MonitorScale] = glGetUniformLocation(shader->program(), "x_MonitorScale");
}

void SpecialVariables::SetUniforms(ShadedElement& config, const UniformVariables& vars)
{
    GLint loc;
    if (loc = UniformLocations[(size_t) Time]; loc != -1)
    {
        float secondsPassed =
            std::chrono::duration_cast<std::chrono::milliseconds>(g.RenderState.Time - config.StartTime).count() / 1000.f;

        glUniform1f(loc, secondsPassed);
    }
    if (loc = UniformLocations[(size_t) FadeIn]; loc != -1)
    {
        float progress = 1.f;
        if (config.FadeState == ShadedElement::FadeIn)
        {
            auto msPassed =
                std::chrono::duration_cast<std::chrono::milliseconds>(g.RenderState.Time - config.FadeStartTime).count();

            progress = msPassed / (config.ActiveShader->FadeInSpeed * 100.f);
        }

        glUniform1f(loc, progress);
    }
    if (loc = UniformLocations[(size_t) FadeOut]; loc != -1)
    {
        float progress = 0.f;
        if (config.FadeState == ShadedElement::FadeOut)
        {
            auto ms_passed =
                std::chrono::duration_cast<std::chrono::milliseconds>(g.RenderState.Time - config.FadeStartTime).count();

            progress = ms_passed / (config.ActiveShader->FadeOutSpeed * 100.f);
        }

        glUniform1f(loc, progress);
    }

    if (loc = UniformLocations[(size_t) WindowSize]; loc != -1)
        glUniform2f(loc, vars.WindowSize.x, vars.WindowSize.y);

    if (loc = UniformLocations[(size_t) CursorPos]; loc != -1)
    {
        Vector2D pos = Pointer::mgr()->position() - vars.WindowPos;
        glUniform2f(loc, (float) pos.x, (float) pos.y);
    }
    if (loc = UniformLocations[(size_t) MonitorScale]; loc != -1)
        glUniform1f(loc, vars.MonitorScale);
}


void ShaderVariant::PrimeUniforms(const Uniforms& args)
{
    Specials.PrimeUniforms(Shader);

    for (auto& [name, _] : args)
    {
        if (UniformLocations.contains(name))
            continue;

        GLint loc = glGetUniformLocation(Shader->program(), name.c_str());
        if (loc == -1)
            throw g.Efmt("Shader failed to find the uniform: '{}'", name);
        UniformLocations[name] = loc;
    }
}

void ShaderVariant::SetUniforms(ShadedElement& config, const UniformVariables& vars) noexcept
{
    GLint prog;
    glGetIntegerv(GL_CURRENT_PROGRAM, &prog);

    glUseProgram(Shader->program());

    Specials.SetUniforms(config, vars);

    for (auto& [name, values] : config.ActiveShader->Args)
    {
        GLint loc = UniformLocations[name];
        switch (values.size())
        {
        case 1:
            glUniform1f(loc, values[0]);
            break;
        case 2:
            glUniform2f(loc, values[0], values[1]);
            break;
        case 3:
            glUniform3f(loc, values[0], values[1], values[2]);
            break;
        case 4:
            glUniform4f(loc, values[0], values[1], values[2], values[3]);
            break;
        }
    }

    glUseProgram(prog);
}


CompiledShaders::~CompiledShaders()
{
    Render::GL::gl()->makeEGLCurrent();
    FragVariants.clear();
}

std::string CompiledShaders::EditShader(std::string originalSource, bool useRGBA)
{
    std::string source = std::string(R"glsl(
uniform float x_Time;
uniform float x_FadeIn;
uniform float x_FadeOut;
uniform vec2  x_CursorPos;
uniform vec2  x_WindowSize;
uniform float x_MonitorScale;

vec4 x_Texture(vec2 texCoord) {

    return
)glsl") + (useRGBA ? "texture(x_Tex, texCoord)" : "vec4(texture(x_Tex, texCoord).rgb, 1.0)") +
                         R"glsl(;
}

vec4 x_TextureOffset(vec2 pixelOffset) {
    return x_Texture(x_TexCoord - pixelOffset / x_WindowSize);
}

struct _darkwindow_sampler2D { bool _; };
_darkwindow_sampler2D _darkwindow_tex = _darkwindow_sampler2D(true);

)glsl" + CustomSource + R"glsl(

vec4 _darkwindow_texture(_darkwindow_sampler2D s, vec2 uv) {
    vec4 c = x_Texture(uv);
    windowShader(c);
    return c;
}
vec4 _darkwindow_texture(sampler2D          s, vec2 uv) { return texture(s, uv); }
vec4 _darkwindow_texture(highp sampler3D    s, vec3 uv) { return texture(s, uv); }
#if USE_EXTERNAL
vec4 _darkwindow_texture(samplerExternalOES s, vec2 uv) { return texture(s, uv); }
#endif

        )glsl";

    replaceIdentifier(source, "x_PixelPos", "(x_TexCoord * x_WindowSize)");

    // So we can provide API stability even if Hyprland changes its variable names
    replaceIdentifier(source, "x_Tex", "tex");
    replaceIdentifier(source, "x_TexCoord", "v_texcoord");

    replaceIdentifier(originalSource, "texture", "_darkwindow_texture");
    replaceIdentifier(originalSource, "tex", "_darkwindow_tex");
    replaceIdentifier(originalSource, "_darkwindow_tex;", "tex;");  // unreplace the uniform lines

    size_t afterTexUniforms = originalSource.find("uniform float alpha;");
    if (afterTexUniforms == std::string::npos)
        throw g.Efmt("Frag source does not contain an occurence of 'uniform float alpha;'");

    originalSource.insert(afterTexUniforms, "\n" + source + "\n\n");
    return originalSource;
}

void CompiledShaders::TestCompilation(const std::string& id, const Uniforms& args)
{
    static const std::string testFragSource = R"glsl(
#version 300 es
precision highp float;

#define USE_RGBA 0
#define USE_DISCARD 0
#define USE_TINT 0
#define USE_ROUNDING 0
#define USE_CM 0
#define USE_TON0MAP 0
#define USE_SDR_MOD 0
#define USE_BLUR 0
#define USE_ICC 0
#define USE_MIRROR 0
#define USE_MOTION_BLUR 0
#define USE_BLUR_ALPHA_MASK 0
#define USE_BLUR_MATTE 0
#define USE_BLUR_PROPORTIONAL 0
#define USE_EXTERNAL 0
#define SOURCE_TF 0
#define TARGET_TF 0

in vec2 v_texcoord;
uniform sampler2D tex;
uniform float alpha;

layout(location = 0) out vec4 fragColor;
void main() {
    // Simple dummy shader for a simple test
    fragColor = texture(tex, v_texcoord);
}
    )glsl";

    std::string testFrag = EditShader(testFragSource, true);
    auto testShader = SP(new CShader());

    Render::GL::gl()->makeEGLCurrent();

    try
    {
        // std::ofstream source("/home/micha4w/Code/Linux/Hypr-DarkWindow/scratchpad/" + id + ".frag");
        // source << testFrag;

        if (!testShader->createProgram(Render::GL::gl()->m_shaders->TEXVERTSRC, testFrag, true, true))
        {
            Log::logger()->log(Log::ERR, "Hypr-DarkWindow", "Failed to compile this Shader: {}", testFrag);
            throw g.Efmt("Failed to compile Shader with Test Source, check logs for details");
        }

        ShaderVariant{ .Shader = testShader }.PrimeUniforms(args);
    }
    catch (...)
    {
        FailedCompilation = true;
        throw;
    }
}

ShaderVariant&
CompiledShaders::GetOrCreateVariant(Render::SShaderVariant features, bool forceRGBA, std::function<SP<CShader>()> create)
{
    try
    {
        auto key = std::pair{ features, forceRGBA };
        auto compiled_it = FragVariants.find(key);
        if (compiled_it != FragVariants.end())
            return compiled_it->second;

        auto newShader = create();
        auto& variant = FragVariants[key] = ShaderVariant{ .Shader = newShader };

        for (auto* instance : Instances)
            variant.PrimeUniforms(instance->Args);

        if (variant.Specials.UniformLocations[(size_t) SpecialVariables::Time] != -1)
            UsesTimeUniform = true;

        if (variant.Specials.UniformLocations[(size_t) SpecialVariables::CursorPos] != -1)
            UsesMousePosUniform = true;

        return variant;
    }
    catch (...)
    {
        FailedCompilation = true;
        throw;
    }
}


void ShadedElement::Changed()
{
    ShaderInstance* prevConfigured = ConfiguredShader;
    ConfiguredShader = nullptr;

    if (RuleShader && DispatchShader)
    {
        if (RuleShader->ID != DispatchShader->ID)
            ConfiguredShader = DispatchShader;
    }
    else if (DispatchShader)
        ConfiguredShader = DispatchShader;
    else if (RuleShader)
        ConfiguredShader = RuleShader;

    if (prevConfigured == ConfiguredShader)
    {
        ActiveShader = FadingOutShader ? FadingOutShader : ConfiguredShader;
        return;
    }

    auto prevStartTime = FadeStartTime;
    auto prevFadeState = FadeState;
    if (!FadingOutShader)
    {
        auto now = Time::steadyNow();
        StartTime = now;
        FadeStartTime = now;
        FadeState = ShadedElement::None;

        if (prevConfigured && prevConfigured->FadeOutSpeed > 0.f)
        {
            FadingOutShader = prevConfigured;
            FadeState = ShadedElement::FadeOut;

            if (prevFadeState == ShadedElement::FadeIn)
            {
                auto ms_passed = std::chrono::duration_cast<std::chrono::milliseconds>(now - prevStartTime).count();
                auto progress = 1.f - ms_passed / (FadingOutShader->FadeInSpeed * 100.f);
                if (progress < 0.f)
                    progress = 0.f;

                FadeStartTime = now - std::chrono::milliseconds((long) (progress * FadingOutShader->FadeOutSpeed * 100.f));
            }
        }
        else if (ConfiguredShader && ConfiguredShader->FadeInSpeed > 0.f)
            FadeState = ShadedElement::FadeIn;
    }
    else if (FadingOutShader == ConfiguredShader)
    {
        auto now = Time::steadyNow();
        FadingOutShader = nullptr;
        FadeStartTime = now;
        FadeState = ShadedElement::None;

        if (prevFadeState == ShadedElement::FadeOut && ConfiguredShader->FadeInSpeed > 0.f)
        {
            auto ms_passed = std::chrono::duration_cast<std::chrono::milliseconds>(now - prevStartTime).count();
            auto progress = 1.f - ms_passed / (ConfiguredShader->FadeOutSpeed * 100.f);
            if (progress < 0.f)
                progress = 0.f;

            FadeStartTime = now - std::chrono::milliseconds((long) (progress * ConfiguredShader->FadeInSpeed * 100.f));
            FadeState = ShadedElement::FadeIn;
        }
    }

    ActiveShader = FadingOutShader ? FadingOutShader : ConfiguredShader;
}