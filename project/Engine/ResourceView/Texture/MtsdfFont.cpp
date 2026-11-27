#include "MtsdfFont.h"
#include <algorithm>
#include <cmath>
#undef min
#undef max
#include <msdfgen.h>
#include <msdfgen-ext.h>

MtsdfFont::~MtsdfFont() {
    Unload();
}

bool MtsdfFont::Load(const std::string& fontFilePath, double glyphScale, double pxRange) {
    Unload();

    glyphScale_ = glyphScale;
    pxRange_ = pxRange;

    ftHandle_ = msdfgen::initializeFreetype();
    if (!ftHandle_) {
        return false;
    }

    fontHandle_ = msdfgen::loadFont(ftHandle_, fontFilePath.c_str());
    if (!fontHandle_) {
        Unload();
        return false;
    }

    // フォント全体の縦メトリクスを取得（EM正規化済み）
    msdfgen::FontMetrics fm{};
    if (msdfgen::getFontMetrics(fm, fontHandle_, msdfgen::FONT_SCALING_EM_NORMALIZED)) {
        metrics_.ascender = fm.ascenderY;
        metrics_.descender = fm.descenderY;
        metrics_.lineHeight = fm.lineHeight;
    }

    return true;
}

void MtsdfFont::Unload() {
    if (fontHandle_) {
        msdfgen::destroyFont(fontHandle_);
        fontHandle_ = nullptr;
    }
    if (ftHandle_) {
        msdfgen::deinitializeFreetype(ftHandle_);
        ftHandle_ = nullptr;
    }
}

bool MtsdfFont::GenerateGlyph(char32_t codepoint, GlyphData& outGlyph) const {
    if (!fontHandle_) {
        return false;
    }

    outGlyph = GlyphData{};
    outGlyph.codepoint = codepoint;

    // 1. グリフのベクター輪郭をロード（1.0 EM = フォントサイズ で正規化）
    msdfgen::Shape shape;
    double advance = 0.0;
    if (!msdfgen::loadGlyph(shape, fontHandle_, codepoint, msdfgen::FONT_SCALING_EM_NORMALIZED, &advance)) {
        return false;
    }
    outGlyph.advance = advance;

    // スペース（半角・全角）など輪郭を持たない文字は画像生成をスキップ
    if (shape.contours.empty()) {
        outGlyph.isWhitespace = true;
        return true;
    }

    // 2. 輪郭の正規化とエッジの色分け（MSDFで鋭い角を保つための必須処理）
    shape.normalize();
    //shape.orientContours();
    msdfgen::edgeColoringSimple(shape, 3.0);

    // 3. バウンディングボックスと余白込みのテクスチャサイズ計算
    const double paddingPx = pxRange_ * 0.5;
    const double paddingEm = paddingPx / glyphScale_;

    msdfgen::Shape::Bounds bounds = shape.getBounds();
    int texWidth = static_cast<int>(std::ceil((bounds.r - bounds.l) * glyphScale_ + paddingPx * 2.0));
    int texHeight = static_cast<int>(std::ceil((bounds.t - bounds.b) * glyphScale_ + paddingPx * 2.0));

    // 極端に小さい文字の安全対策
    texWidth = std::max(texWidth, 1);
    texHeight = std::max(texHeight, 1);

    outGlyph.width = texWidth;
    outGlyph.height = texHeight;

    // 描画時のQuad配置用メトリクスを保存（余白分を含めた実際の表示矩形）
    outGlyph.planeLeft = bounds.l - paddingEm;
    outGlyph.planeBottom = bounds.b - paddingEm;
    outGlyph.planeRight = outGlyph.planeLeft + (static_cast<double>(texWidth) / glyphScale_);
    outGlyph.planeTop = outGlyph.planeBottom + (static_cast<double>(texHeight) / glyphScale_);

    // 4. MTSDF (RGB: MSDF, A: True SDF) の生成
    msdfgen::Vector2 translate(-bounds.l + paddingEm, -bounds.b + paddingEm);
    msdfgen::SDFTransformation transformation(
        msdfgen::Projection(glyphScale_, translate),
        msdfgen::Range(pxRange_ / glyphScale_)
    );

    msdfgen::Bitmap<float, 4> mtsdf(texWidth, texHeight);
    msdfgen::generateMTSDF(mtsdf, shape, transformation);
    // 重なり合う輪郭の交差部が「外側(< 0.5)」に反転するのをフォント標準規則で補正
    msdfgen::distanceSignCorrection(mtsdf, shape, transformation, msdfgen::FILL_NONZERO);

    // 5. DirectX 12 用に Y軸を上下反転しつつ RGBA8 (0~255) へ変換
    outGlyph.rgbaPixels.resize(static_cast<size_t>(texWidth) * texHeight * 4);
    for (int y = 0; y < texHeight; ++y) {
        int srcY = (texHeight - 1) - y; // msdfgenは左下原点、DirectXは左上原点のため反転
        for (int x = 0; x < texWidth; ++x) {
            const float* srcPixel = mtsdf(x, srcY);
            size_t dstIdx = (static_cast<size_t>(y) * texWidth + x) * 4;
            for (int c = 0; c < 4; ++c) {
                float clamped = std::clamp(srcPixel[c], 0.0f, 1.0f);
                outGlyph.rgbaPixels[dstIdx + c] = static_cast<uint8_t>(clamped * 255.0f + 0.5f);
            }
        }
    }

    return true;
}

std::vector<char32_t> MtsdfFont::DecodeUtf8(const std::string& utf8Text) {
    std::vector<char32_t> result;
    result.reserve(utf8Text.size());

    size_t i = 0;
    const size_t len = utf8Text.size();
    while (i < len) {
        uint8_t c = static_cast<uint8_t>(utf8Text[i]);
        char32_t cp = 0;
        size_t extraBytes = 0;

        if ((c & 0x80) == 0) {
            cp = c;
            extraBytes = 0;
        }
        else if ((c & 0xE0) == 0xC0) {
            cp = c & 0x1F;
            extraBytes = 1;
        }
        else if ((c & 0xF0) == 0xE0) {
            cp = c & 0x0F;
            extraBytes = 2;
        }
        else if ((c & 0xF8) == 0xF0) {
            cp = c & 0x07;
            extraBytes = 3;
        }
        else {
            // 不正なバイトはスキップ
            ++i;
            continue;
        }

        if (i + extraBytes >= len) {
            break;
        }

        for (size_t b = 1; b <= extraBytes; ++b) {
            cp = (cp << 6) | (static_cast<uint8_t>(utf8Text[i + b]) & 0x3F);
        }

        result.push_back(cp);
        i += 1 + extraBytes;
    }

    return result;
}