// Android keeps cell light and exposure in one native-resolution atlas.
// The grid only uses red and blue. A green plane goes through the direct path.
// Included inside namespace grpp in beam_renderer.cpp.
void BeamRenderer::drawAtlas(const std::vector<GridPlane> &planes, float sx, float sy, float w,
                             int width, int height, int x, int y, bool clearFrame) {
    constexpr int Size = 1024, Pad = 2;
    auto &slots = slots_;
    if (planes.size() > slots.size())
        throw std::runtime_error("Atlas plane capacity exceeded");
    const bool resized = cacheSx_ != sx || cacheSy_ != sy || cacheWidth_ != w;
    cacheSx_ = sx;
    cacheSy_ = sy;
    cacheWidth_ = w;
    std::array<size_t, 32> order{};
    int candidates = 0;
    bool fits = !resized, hasResident = false;
    int baked = 0, dirty = 0;
    for (auto &s : slots) {
        s.placed = false;
        if (resized) {
            s.shape = {};
            s.resident = false;
            s.spaceX = s.spaceY = 0;
        }
    }
    // Reuse planning storage across all planes of this frame.
    std::vector<Rect> arms;
    std::vector<unsigned char> used;
    struct Run {
        int left, right, top;
    };
    std::vector<Run> active, next;
    constexpr float tolerance = .02f;
    // Exclude moving planes at depth 2048 and closer from approximate reuse.
    const float nearEnergy = backgroundBeamEnergy(2048.);
    for (size_t pi = 0; pi < planes.size(); ++pi) {
        const auto &p = planes[pi];
        // The shipped palettes never use green. A future plane with green
        // goes through direct rendering so that it keeps all three channels.
        if ((p.color & 0x00ff0000u) || !packOriginalColor(p.color) || p.energy <= 0 ||
            p.lastX < p.firstX || p.lastY < p.firstY)
            continue;
        auto &slot = slots[pi];
        const auto &anchor = slot.shape;
        // Compare against the last bake. Projection follows the current
        // frame, while only distant cells can tolerate a small scale change.
        const bool stationary = p.rx == anchor.rx && p.ry == anchor.ry;
        const bool distant = p.energy < nearEnergy && anchor.energy < nearEnergy;
        const bool reuse = anchor.shades == p.shades && anchor.mode == p.mode &&
                           (p.rx == p.ry) == (anchor.rx == anchor.ry) && (stationary || distant) &&
                           std::abs(p.spacing - anchor.spacing) <= anchor.spacing * tolerance &&
                           std::abs(p.energy - anchor.energy) <= anchor.energy * tolerance;
        if (!reuse) {
            slot.resident = false;
            slot.shape = p;
            slot.rects.clear();
            const int n = p.shades, rows = p.mode == 3 ? 2 : 1;
            const float reach = std::min(64.f, std::max(2.f, w * (p.mode == 1 ? 3 : 4) * 2));
            arms.clear();
            auto add = [&](double ax, double ay, double bx, double by) {
                arms.push_back(
                    {float(std::min(ax, bx) * sx) - reach, float(std::min(ay, by) * sy) - reach,
                     float(std::max(ax, bx) * sx) + reach, float(std::max(ay, by) * sy) + reach});
            };
            if (p.mode == 0) {
                add(-p.rx, 0, p.rx, 0);
                add(0, -p.ry, 0, p.ry);
            } else if (p.mode == 1) {
                for (int i = 0; i < n; ++i) {
                    double xx = p.rx - i * p.rx / n, yy = p.ry - i * p.ry / n;
                    add(-xx, 0, -xx, 0);
                    add(xx, 0, xx, 0);
                    add(0, -yy, 0, -yy);
                    add(0, yy, 0, yy);
                }
            } else {
                for (int row = 0; row < rows; ++row) {
                    double yy = p.mode == 3 ? (row == 0 ? -p.ry : p.ry) : 0;
                    add(-p.rx, yy, 0, yy);
                    add(p.rx, yy, 0, yy);
                }
                if (std::abs(p.rx - p.ry) < 1.e-8) {
                    for (int row = 0; row < rows; ++row) {
                        double xx = p.mode == 3 ? (row == 0 ? -p.rx : p.rx) : 0;
                        add(xx, -p.ry, xx, 0);
                        add(xx, p.ry, xx, 0);
                    }
                } else
                    for (int i = 0; i < n; ++i)
                        for (int row = 0; row < rows; ++row) {
                            double xx = p.mode == 3 ? (row == 0 ? -p.rx : p.rx) : 0,
                                   top = -p.ry + i * p.rx / n,
                                   bottom = p.ry - p.ry / n - i * p.rx / n;
                            add(xx, top, xx, top + p.ry / n);
                            add(xx, bottom, xx, bottom + p.ry / n);
                        }
            }
            slot.plane = int(pi);
            slot.loX = slot.loY = 1.e30f;
            slot.hiX = slot.hiY = -1.e30f;
            double fill = 0;
            for (auto r : arms) {
                slot.loX = std::min(slot.loX, r.x0);
                slot.loY = std::min(slot.loY, r.y0);
                slot.hiX = std::max(slot.hiX, r.x1);
                slot.hiY = std::max(slot.hiY, r.y1);
                fill += (r.x1 - r.x0) * (r.y1 - r.y0);
            }
            slot.width = int(std::ceil(slot.hiX - slot.loX)) + 2 * Pad;
            slot.height = int(std::ceil(slot.hiY - slot.loY)) + 2 * Pad;
            if (slot.width > Size || slot.height > Size)
                continue;
            const float tile = std::max(4.f, 4 * w);
            const int nx = int(std::ceil((slot.hiX - slot.loX) / tile)),
                      ny = int(std::ceil((slot.hiY - slot.loY) / tile));
            used.assign(size_t(nx) * ny, 0);
            for (auto r : arms) {
                int ax = std::clamp(int(std::floor((r.x0 - slot.loX) / tile)), 0, nx - 1),
                    bx = std::clamp(int(std::floor((r.x1 - slot.loX) / tile)), 0, nx - 1),
                    ay = std::clamp(int(std::floor((r.y0 - slot.loY) / tile)), 0, ny - 1),
                    by = std::clamp(int(std::floor((r.y1 - slot.loY) / tile)), 0, ny - 1);
                for (int yy = ay; yy <= by; ++yy)
                    std::fill_n(used.data() + size_t(yy) * nx + ax, bx - ax + 1, uint8_t(1));
            }
            // Merge identical occupied row runs; rectangles remain disjoint.
            active.clear();
            auto close = [&](Run r, int bottom) {
                slot.rects.push_back({slot.loX + r.left * tile, slot.loY + r.top * tile,
                                      std::min(slot.hiX, slot.loX + r.right * tile),
                                      std::min(slot.hiY, slot.loY + bottom * tile)});
            };
            for (int yy = 0; yy <= ny; ++yy) {
                next.clear();
                if (yy < ny)
                    for (int xx = 0; xx < nx;) {
                        if (!used[size_t(yy) * nx + xx]) {
                            ++xx;
                            continue;
                        }
                        int right = xx;
                        while (right < nx && used[size_t(yy) * nx + right])
                            ++right;
                        Run run{xx, right, yy};
                        for (auto a : active)
                            if (a.left == xx && a.right == right)
                                run.top = a.top;
                        next.push_back(run);
                        xx = right;
                    }
                for (auto a : active) {
                    bool continued = false;
                    for (auto b : next)
                        if (a.left == b.left && a.right == b.right) {
                            continued = true;
                            break;
                        }
                    if (!continued)
                        close(a, yy);
                }
                active.swap(next);
            }
            double stampFill = 0;
            for (auto r : slot.rects)
                stampFill += (r.x1 - r.x0) * (r.y1 - r.y0);
            slot.fill = fill;
            slot.stampFill = stampFill;
        }
        if (slot.width > Size || slot.height > Size)
            continue;
        int cols = 0, rowsVisible = 0;
        for (int ix = p.firstX; ix <= p.lastX; ++ix) {
            const float cx = float((p.x + ix * p.spacing + .5) * sx);
            cols += cx + slot.hiX >= 0 && cx + slot.loX <= width;
        }
        for (int iy = p.firstY; iy <= p.lastY; ++iy) {
            const float cy = float((p.y + iy * p.spacing + .5) * sy);
            rowsVisible += cy + slot.hiY >= 0 && cy + slot.loY <= height;
        }
        const int visible = cols * rowsVisible;
        if (visible < 2)
            continue;
        const double directCost = visible * slot.fill,
                     bakeCost = slot.fill + visible * slot.stampFill * .35;
        if (bakeCost >= directCost * .8)
            continue;
        slot.merit = (directCost - bakeCost) / (slot.width * slot.height);
        order[candidates++] = pi;
    }
    std::sort(order.begin(), order.begin() + candidates,
              [&](size_t a, size_t b) { return slots[a].merit > slots[b].merit; });
    int cursorX = 0, cursorY = 0, rowHeight = 0;
    for (int k = 0; k < candidates; ++k) {
        auto i = order[k];
        auto &s = slots[i];
        int nx = cursorX, ny = cursorY, rh = rowHeight;
        if (nx + s.width > Size) {
            nx = 0;
            ny += rh;
            rh = 0;
        }
        if (ny + s.height > Size)
            continue;
        if (s.resident && s.ink == planes[i].color)
            hasResident = true;
        if (s.ink != planes[i].color)
            s.resident = false;
        fits = fits && s.width <= s.spaceX && s.height <= s.spaceY;
        s.x = nx;
        s.y = ny;
        s.placed = true;
        cursorX = nx + s.width;
        cursorY = ny;
        rowHeight = std::max(rh, s.height);
    }
    // A single growing cell should not evict unrelated light. Keep the selected
    // cells in place and look for a hole for each newcomer, largest first.
    auto repair = [&](bool keepSlack, int cutoff) {
        struct Box {
            int x, y, right, bottom;
        };
        std::array<Box, 32> occupied;
        std::array<Slot *, 32> pending;
        int fixed = 0, count = 0;
        // Ordered left edges let us skip all blocked horizontal positions
        // in one pass per candidate row. There are at most 32 rectangles.
        auto occupy = [&](Box rect) {
            int j = fixed++;
            while (j && occupied[j - 1].x > rect.x) {
                occupied[j] = occupied[j - 1];
                --j;
            }
            occupied[j] = rect;
        };
        for (auto &s : slots) {
            if (!s.placed)
                continue;
            const bool pinned = keepSlack ? s.width <= s.spaceX && s.height <= s.spaceY
                                          : s.resident && s.homeY + s.height <= cutoff;
            if (pinned) {
                s.x = s.homeX;
                s.y = s.homeY;
                const int dx = keepSlack ? s.spaceX : s.width;
                const int dy = keepSlack ? s.spaceY : s.height;
                occupy({s.x, s.y, s.x + dx, s.y + dy});
            } else {
                pending[count++] = &s;
            }
        }
        std::sort(pending.begin(), pending.begin() + count,
                  [](auto *a, auto *b) { return a->height > b->height; });
        for (int i = 0; i < count; ++i) {
            auto &s = *pending[i];
            const int pad = keepSlack ? 8 : 0;
            const int dx = s.width + pad, dy = s.height + pad;
            int xx = 0, yy = 0;
            if (dx > Size)
                return false;
            while (yy + dy <= Size) {
                int nextY = Size;
                xx = 0;
                for (int j = 0; j < fixed; ++j) {
                    const auto &r = occupied[j];
                    if (xx + dx <= r.x)
                        break;
                    if (yy >= r.bottom || yy + dy <= r.y || xx >= r.right)
                        continue;
                    nextY = std::min(nextY, r.bottom);
                    xx = r.right;
                    if (xx + dx > Size)
                        break;
                }
                if (xx + dx <= Size)
                    break;
                // No gap can open before one of the blockers ends.
                yy = nextY;
            }
            if (yy + dy > Size)
                return false;
            s.x = xx;
            s.y = yy;
            s.spaceX = dx;
            s.spaceY = dy;
            occupy({xx, yy, xx + dx, yy + dy});
        }
        if (!keepSlack)
            for (auto &s : slots) {
                s.spaceX = s.width;
                s.spaceY = s.height;
            }
        return true;
    };
    // Only reclaim space if we have rendered light worth preserving. Each
    // retry pins fewer rectangles. No attempt changes home coordinates until
    // the whole layout succeeds, so failed attempts cannot invalidate a hit.
    auto preserve = [&]() {
        if (!hasResident)
            return false;
        if (repair(true, Size) || repair(false, Size))
            return true;
        // Rebuild just the bottom quarter, then the bottom half, before
        // resorting to the complete shelf repack.
        return repair(false, Size * 3 / 4) || repair(false, Size / 2);
    };
    // Preserve the original cost ranking and selection. Hold addresses until
    // the selected cells outgrow their reserved rectangles. Never evict for slack.
    if (resized) {
        // The first frame has nothing to retain. Use the shelf positions so
        // a fresh scene matches the reference, down to texture rounding.
        for (auto &s : slots) {
            s.spaceX = s.width;
            s.spaceY = s.height;
        }
    } else if (!fits && !preserve()) {
        std::array<Slot *, 32> selected{};
        int count = 0;
        for (auto &s : slots)
            if (s.placed)
                selected[count++] = &s;
        std::sort(selected.begin(), selected.begin() + count,
                  [](const Slot *a, const Slot *b) { return a->height > b->height; });
        for (int pad : {8, 2, 0}) {
            fits = true;
            int xx = 0, yy = 0, row = 0;
            for (int j = 0; j < count; ++j) {
                auto &s = *selected[j];
                int dx = s.width + pad, dy = s.height + pad;
                if (xx + dx > Size) {
                    yy += row;
                    row = xx = 0;
                }
                if (dx > Size || yy + dy > Size) {
                    fits = false;
                    break;
                }
                s.x = xx;
                s.y = yy;
                s.spaceX = dx;
                s.spaceY = dy;
                row = std::max(row, dy);
                xx += dx;
            }
            if (fits)
                break;
        }
        if (!fits) {
            // Restore the known-good shelf layout.
            int xx = 0, yy = 0, row = 0;
            for (int k = 0; k < candidates; ++k) {
                auto &s = slots[order[k]];
                if (!s.placed)
                    continue;
                if (xx + s.width > Size) {
                    yy += row;
                    row = xx = 0;
                }
                s.x = xx;
                s.y = yy;
                s.spaceX = s.width;
                s.spaceY = s.height;
                xx += s.width;
                row = std::max(row, s.height);
            }
        }
        fits = false;
    }
    for (auto &slot : slots) {
        if (slot.placed) {
            if (fits) {
                slot.x = slot.homeX;
                slot.y = slot.homeY;
            }
            if (slot.homeX != slot.x || slot.homeY != slot.y)
                slot.resident = false;
            slot.homeX = slot.x;
            slot.homeY = slot.y;
            ++baked;
            if (!slot.resident)
                ++dirty;
        } else {
            slot.resident = false;
            slot.spaceX = slot.spaceY = 0;
        }
    }
    auto startComposite = [&]() {
        if (clearFrame) {
            glDisable(GL_SCISSOR_TEST);
            glClearColor(0, 0, 0, 0);
            glClear(GL_COLOR_BUFFER_BIT);
            glEnable(GL_SCISSOR_TEST);
        }
    };
    if (!baked) {
        startComposite();
        drawGridPlanes(planes, sx, sy, w, width, height, x, y);
        return;
    }
    if (!stampProgram_) {
        const char *vertex = R"(#version 300 es
precision highp float;
layout(location=0) in vec4 rect;layout(location=1) in vec4 atlasRect;
uniform vec2 viewportSize;uniform vec2 atlasSize;out vec2 uv;
void main(){vec2 q=vec2(float(gl_VertexID&1),float(gl_VertexID>>1));vec2 p=mix(rect.xy,rect.zw,q),a=mix(atlasRect.xy,atlasRect.zw,q);uv=vec2(a.x/atlasSize.x,1.-a.y/atlasSize.y);gl_Position=vec4(p*vec2(2.,-2.)/viewportSize+vec2(-1.,1.),0,1);})";
        const char *fragment = R"(#version 300 es
precision highp float;in vec2 uv;uniform highp sampler2D radianceAtlas;
layout(location=0) out vec4 colour;layout(location=1) out vec4 coverage;
void main(){
    vec3 cell=textureLod(radianceAtlas,uv,0.).rgb;
    colour=vec4(cell.r,0,cell.b,0);
    coverage=vec4(cell.g,0,0,0);
    if(all(equal(cell,vec3(0)))) discard;
})";
        unsigned v = compileBeam(GL_VERTEX_SHADER, vertex),
                 f = compileBeam(GL_FRAGMENT_SHADER, fragment);
        stampProgram_ = glCreateProgram();
        glAttachShader(stampProgram_, v);
        glAttachShader(stampProgram_, f);
        glLinkProgram(stampProgram_);
        glDeleteShader(v);
        glDeleteShader(f);
        int linked = 0;
        glGetProgramiv(stampProgram_, GL_LINK_STATUS, &linked);
        if (!linked)
            throw std::runtime_error("Atlas stamp link failed");
        stampUniforms_.load(stampProgram_);
        glGenVertexArrays(1, &stampVao_);
        glBindVertexArray(stampVao_);
        glGenBuffers(1, &stampBuffer_);
        glBindBuffer(GL_ARRAY_BUFFER, stampBuffer_);
        for (unsigned i = 0; i < 2; ++i) {
            glEnableVertexAttribArray(i);
            glVertexAttribPointer(i, 4, GL_FLOAT, GL_FALSE, sizeof(Stamp),
                                  reinterpret_cast<void *>(size_t(i) * 4 * sizeof(float)));
            glVertexAttribDivisor(i, 1);
        }
    }
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    if (!atlasFramebuffer_) {
        glGenFramebuffers(1, &atlasFramebuffer_);
        glBindFramebuffer(GL_FRAMEBUFFER, atlasFramebuffer_);
        glGenTextures(1, &atlasLight_);
        glBindTexture(GL_TEXTURE_2D, atlasLight_);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB10_A2, Size, Size, 0, GL_RGBA,
                     GL_UNSIGNED_INT_2_10_10_10_REV, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, atlasLight_, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("Atlas framebuffer incomplete");
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    const bool full = dirty == baked;
    if (dirty) {
        glBindFramebuffer(GL_FRAMEBUFFER, atlasFramebuffer_);
        glClearColor(0, 0, 0, 0);
        if (full) {
            glDisable(GL_SCISSOR_TEST);
            glClear(GL_COLOR_BUFFER_BIT);
            glEnable(GL_SCISSOR_TEST);
        }
        std::vector<GridPlane> bake;
        bake.reserve(baked);
        for (auto &slot : slots) {
            if (!slot.placed || (!full && slot.resident))
                continue;
            if (!full) {
                glScissor(slot.x, Size - slot.y - slot.height, slot.width, slot.height);
                glClear(GL_COLOR_BUFFER_BIT);
            }
            auto p = slot.shape;
            p.color = planes[size_t(slot.plane)].color;
            p.x = (slot.x + Pad - slot.loX) / sx - .5;
            p.y = (slot.y + Pad - slot.loY) / sy - .5;
            p.firstX = p.lastX = p.firstY = p.lastY = 0;
            bake.push_back(p);
            slot.ink = p.color;
            slot.resident = true;
        }
        drawGridPlanes(bake, sx, sy, w, Size, Size, 0, 0, 1.f, true);
        glBindFramebuffer(GL_FRAMEBUFFER, radianceFramebuffer_);
        glViewport(x, y, width, height);
        glScissor(x, y, width, height);
    }
    startComposite();
    stamps_.clear();
    std::vector<GridPlane> direct;
    auto flushStamps = [&]() {
        if (stamps_.empty())
            return;
        glUseProgram(stampProgram_);
        glBindVertexArray(stampVao_);
        glBindBuffer(GL_ARRAY_BUFFER, stampBuffer_);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(stamps_.size() * sizeof(Stamp)), stamps_.data(),
                     GL_STREAM_DRAW);
        glUniform2f(stampUniforms_.get(Uniform::ViewportSize), float(width), float(height));
        glUniform2f(stampUniforms_.get(Uniform::AtlasSize), Size, Size);
        glUniform1i(stampUniforms_.get(Uniform::RadianceAtlas), 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, atlasLight_);
        glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_COLOR, GL_ONE, GL_ONE);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, int(stamps_.size()));
        stamps_.clear();
    };
    // Both paths use screen blending for light and coverage. Keep their
    // batches contiguous, preserving order inside each group.
    direct.reserve(planes.size());
    for (size_t pi = 0; pi < planes.size(); ++pi) {
        const auto &p = planes[pi];
        if (!slots[pi].placed) {
            direct.push_back(p);
            continue;
        }
        const auto &slot = slots[pi];
        // Keep the current projection even when a cell's light is reused.
        const float ratio = float(p.spacing / slot.shape.spacing);
        templateStamps_.clear();
        for (auto r : slot.rects) {
            templateStamps_.push_back(
                {r.x0 * ratio, r.y0 * ratio, r.x1 * ratio, r.y1 * ratio,
                 slot.x + Pad + (r.x0 - slot.loX), slot.y + Pad + (r.y0 - slot.loY),
                 slot.x + Pad + (r.x1 - slot.loX), slot.y + Pad + (r.y1 - slot.loY)});
        }
        for (int ix = p.firstX; ix <= p.lastX; ++ix) {
            const float cx = float((p.x + ix * p.spacing + .5) * sx);
            for (int iy = p.firstY; iy <= p.lastY; ++iy) {
                const float cy = float((p.y + iy * p.spacing + .5) * sy);
                for (auto r : templateStamps_) {
                    r.x0 += cx;
                    r.x1 += cx;
                    r.y0 += cy;
                    r.y1 += cy;
                    if (r.x1 < 0 || r.x0 > width || r.y1 < 0 || r.y0 > height)
                        continue;
                    stamps_.push_back(r);
                    if (stamps_.size() == 8192)
                        flushStamps();
                }
            }
        }
    }
    flushStamps();
    if (!direct.empty())
        drawGridPlanes(direct, sx, sy, w, width, height, x, y);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE_MINUS_SRC_ALPHA);
}
