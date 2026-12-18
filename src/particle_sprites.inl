// Native-size, neutral point shapes. R holds linear core + halo light,
// G holds the encoded exposure used by the existing intersection pass.
struct GlesRenderer::PointCache {
    struct Point {
        float x, y, radius, row, r, g, b;
    };
    // The last potentially visible sample along an axis bounds the entire
    // radially decreasing profile, including its bilinear filter footprint.
    static constexpr int Levels = 32;
    static constexpr float Peak = BeamIntensity * PointBoost * RadianceEncodingScale;
    std::array<std::array<float, Levels>, 3> radiusForTint{};
    std::vector<Point> stamps;
    std::vector<unsigned char> flags;
    unsigned texture = 0, program = 0, vao = 0, buffer = 0;
    int layout = -1, pitch = 0, pending = 0;
    size_t first = 0;
    std::array<float, 3> widths{};
    ~PointCache() {
        glDeleteTextures(1, &texture);
        glDeleteBuffers(1, &buffer);
        glDeleteVertexArrays(1, &vao);
        glDeleteProgram(program);
    }
    void init() {
        const char *vertex = R"POINT(#version 300 es
precision highp float;
layout(location=0) in vec4 point;
layout(location=1) in vec3 energy;
uniform vec4 layoutInfo;
out vec2 uv;
flat out vec3 tint;
void main(){
    vec2 d=(vec2(float(gl_VertexID&1),float(gl_VertexID>>1))*2.-1.)*point.z;
    uv=vec2(.5,point.w)+d*layoutInfo.zw;
    tint=energy;
    gl_Position=vec4((point.xy+d)*layoutInfo.xy+vec2(-1.,1.),0.,1.);
})POINT";
        const char *fragment = R"POINT(#version 300 es
precision highp float;
uniform highp sampler2D shapes;
in vec2 uv;
flat in vec3 tint;
layout(location=0) out vec4 colour;
layout(location=1) out vec4 coverage;
void main(){
    vec2 p=texture(shapes,uv).rg;
    vec3 x=p.r*tint;
    // Fourth-order response for regular point energies, x <= 0.426.
    // Skip only contributions below half a code in both output buffers.
    if (max(max(x.r,x.g),x.b)<.49/1023. && p.g<.49/255.) discard;
    colour=vec4(x*(1.+x*(-.5+x*(.16666667-x*.038))),0.);
    coverage=vec4(p.g,0.,0.,0.);
})POINT";
        program = spriteProgram(fragment, vertex);
        glUseProgram(program);
        layout = glGetUniformLocation(program, "layoutInfo");
        glUniform1i(glGetUniformLocation(program, "shapes"), 2);
        glGenTextures(1, &texture);
        glGenVertexArrays(1, &vao);
        glGenBuffers(1, &buffer);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
        glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(Point), nullptr);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Point),
                              reinterpret_cast<void *>(4 * sizeof(float)));
        for (int a = 0; a < 2; ++a) {
            glEnableVertexAttribArray(a);
            glVertexAttribDivisor(a, 1);
        }
    }
    static float reach(float w) { return std::clamp(8.f * w, 2.f, 64.f); }
    void rebuild(const std::array<float, 3> &sizes) {
        if (!program)
            init();
        widths = sizes;
        // Odd pitch centers the peak on a texel. Include a filtering guard.
        pitch = 3 + 2 * int(std::ceil(reach(widths.back())));
        std::vector<float> data(6 * pitch * pitch);
        for (int i = 0; i < 3; ++i) {
            const float w = widths[i], aa = w * w + .46209812f, halo = 16 * w * w;
            const float limit = reach(w) * reach(w);
            const float gain = w / std::sqrt(aa);
            for (int y = 0; y < pitch; ++y) {
                for (int x = 0; x < pitch; ++x) {
                    int dx = x - pitch / 2, dy = y - pitch / 2;
                    float d = float(dx * dx + dy * dy);
                    if (d >= limit)
                        continue;
                    float core = std::exp2(-4 * d / aa);
                    float t = std::min(1.f, (limit - d) / (limit * .4375f));
                    float fade = t * t * (3 - 2 * t);
                    float glow = .22f * std::exp2(-4 * d / halo) +
                                 .018f * std::exp2(-4 * d / (halo * 5.29f));
                    size_t index = 2 * ((i * pitch + y) * pitch + x);
                    data[index] = core * gain + .38f * glow * fade;
                    data[index + 1] = 1 - std::exp(-.5f * core);
                }
            }
            // Build bounds only when presentation scale changes. Match the
            // fragment discard for both buffers, with a margin for RG16F and
            // sampling precision. Round the tint up, never to the nearest bin.
            for (int k = 0; k < Levels; ++k) {
                const float tint = Peak * (k + 1) / Levels;
                float radius = reach(w);
                for (int dx = 1; dx <= pitch / 2; ++dx) {
                    const size_t idx = 2 * ((i * pitch + pitch / 2) * pitch + pitch / 2 + dx);
                    const float light = data[idx] * tint, coverage = data[idx + 1];
                    if (light >= .48f / 1023 || coverage >= .48f / 255)
                        continue;
                    auto fraction = [](float a, float b, float cutoff) {
                        return a <= cutoff ? 0.f : (a - cutoff) / (a - b);
                    };
                    float t = std::max(fraction(data[idx - 2] * tint, light, .48f / 1023),
                                       fraction(data[idx - 1], coverage, .48f / 255));
                    radius = std::min(radius, dx - 1 + t + .125f);
                    break;
                }
                radiusForTint[i][k] = radius;
            }
        }
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16F, pitch, pitch * 3, 0, GL_RG, GL_FLOAT, data.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glActiveTexture(GL_TEXTURE0);
    }
    enum : unsigned char { Fallback, Cached, Outside };
    unsigned char status(size_t i) const {
        return i < flags.size() ? flags[i] : static_cast<unsigned char>(Fallback);
    }
    void prepare(const Canvas &canvas, int width, int height, float correction) {
        pending = 0;
        first = 0;
        flags.clear();
        stamps.clear();
        if (width <= 0 || height <= 0 || !canvas.decorativeGrid().valid)
            return;
        const auto &draws = canvas.draws();
        if (canvas.decorativeGrid().gpuMode < 4 && std::any_of(
                                                       draws.begin(), draws.end(),
                                                       [](const Draw &d) {
                                                           return d.sheet == -3 &&
                                                                  !d.referenceOnly &&
                                                                  d.decorative && d.patternedBeam &&
                                                                  d.x == d.endX && d.y == d.endY;
                                                       }))
            return;
        // Match the expansion transform before converting to physical pixels.
        const auto physical = [height](float v) {
            return std::clamp(2 * v * (height / 720.f), .35f, 16.f);
        };
        const std::array<float, 3> sizes{physical(.65f * correction), physical(correction),
                                         physical(1.3f * correction)};
        flags.resize(draws.size(), 0);
        for (size_t i = 0; i < draws.size(); ++i) {
            const auto &d = draws[i];
            if (d.sheet != -3 || d.referenceOnly || d.patternedBeam || d.decorative ||
                d.x != d.endX || d.y != d.endY || d.rampSteps || !d.color || d.energy <= 0)
                continue;
            if (!std::isfinite(d.energy) || !std::isfinite(d.beamWidth) || !std::isfinite(d.x) ||
                !std::isfinite(d.y))
                continue;
            const float w = physical(d.beamWidth), radius = reach(w);
            const float x = (d.x * 640.f / canvas.width()) * (width / 640.f);
            const float y = (d.y * 480.f / canvas.height()) * (height / 480.f);
            int row = w == sizes[1] ? 1 : w == sizes[2] ? 2 : w == sizes[0] ? 0 : -1;
            if (row < 0 || d.energy > 1.f)
                continue;
            // Falling back here would split the batch and submit an invisible beam.
            if (x + radius < 0 || x - radius > width || y + radius < 0 || y - radius > height) {
                flags[i] = Outside;
                continue;
            }
            if (stamps.empty() && widths != sizes)
                rebuild(sizes);
            auto c = expand565(d.color, false);
            float gain =
                std::min(8.f, d.energy) * BeamIntensity * PointBoost * RadianceEncodingScale / 255;
            flags[i] = Cached;
            const float peak = std::max({c.r, c.g, c.b}) * gain;
            const int level = std::min(Levels - 1, int(peak * (Levels / Peak)));
            const float bound = radiusForTint[row][level];
            stamps.push_back({x, y, bound, (row + .5f) / 3, c.r * gain, c.g * gain, c.b * gain});
        }
    }
    void draw(int width, int height) {
        glUseProgram(program);
        glUniform4f(layout, 2.f / width, -2.f / height, 1.f / pitch, 1.f / (pitch * 3));
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
        glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_COLOR, GL_ONE, GL_ONE);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(pending * sizeof(Point)), stamps.data() + first,
                     GL_STREAM_DRAW);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, pending);
        glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE_MINUS_SRC_ALPHA);
        first += pending;
        pending = 0;
    }
};
