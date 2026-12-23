#pragma once
// 샘플 공용: 확인 함수와 코드로 그리는 간단한 그림 (외부 에셋 없음)
#include <algorithm>
#include <cstdlib>
#include <iostream>

#include <spriteryta/Spriteryta.hpp>

namespace sample {
using namespace spriteryta;

inline void check(bool ok, std::string_view what) {
    std::cout << (ok ? "  ok   " : "  FAIL ") << what << '\n';
    if (!ok) {
        std::exit(1);
    }
}
template <class T>
T need(Result<T> r) {
    if (!r) {
        std::cerr << r.error().describe() << '\n';
        std::exit(1);
    }
    return std::move(*r);
}
inline void need(const Result<void>& r) {
    if (!r) {
        std::cerr << r.error().describe() << '\n';
        std::exit(1);
    }
}

// 정수 연산만 쓰는 그리기 — 어디서나 같은 그림이 나온다
class Canvas {
public:
    Canvas(u32 w, u32 h) : m_pixels(need(PixelBuffer::create({w, h}))) {}
    void dot(int x, int y, Color c) {
        if (x >= 0 && y >= 0 && x < static_cast<int>(m_pixels.width()) && y < static_cast<int>(m_pixels.height())) {
            m_pixels.set(static_cast<u32>(x), static_cast<u32>(y), c);
        }
    }
    void rect(int x, int y, int w, int h, Color c) {
        for (int j = y; j < y + h; ++j) {
            for (int i = x; i < x + w; ++i) {
                dot(i, j, c);
            }
        }
    }
    void ellipse(int cx, int cy, int rx, int ry, Color c) {
        for (int j = -ry; j <= ry; ++j) {
            for (int i = -rx; i <= rx; ++i) {
                if (i * i * ry * ry + j * j * rx * rx <= rx * rx * ry * ry) {
                    dot(cx + i, cy + j, c);
                }
            }
        }
    }
    void line(int x0, int y0, int x1, int y1, Color c) {
        const int n = std::max({std::abs(x1 - x0), std::abs(y1 - y0), 1});
        for (int i = 0; i <= n; ++i) {
            rect(x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n, 2, 2, c);
        }
    }
    PixelBuffer take() { return std::move(m_pixels); }

private:
    PixelBuffer m_pixels;
};
} // namespace sample
