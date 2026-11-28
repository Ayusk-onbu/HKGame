#include "MyGui.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cassert>

void MyGui::BeginFrame(const MyGuiInput& input) {
    input_ = input;
    hoveredWidgetId_ = 0;
    wantCaptureMouse_ = false;
    isMouseConsumed_ = false;
}

void MyGui::EndFrame() {
    for (auto& [id, win] : windows_) {
        if (win.isDragging) {
            if (input_.mouseDown) {
                win.pos.x = input_.mousePos.x - win.dragOffset.x;
                win.pos.y = input_.mousePos.y - win.dragOffset.y;
                wantCaptureMouse_ = true;
            }
            else {
                win.isDragging = false;
            }
        }
    }

    if (input_.mouseReleased || !input_.mouseDown) {
        activeWidgetId_ = 0;
    }
}

bool MyGui::BeginWindow(
    const std::string& title,
    const Vector2& defaultPos,
    float width,
    float rotationRad,
    MyGuiWindowFlags flags,
    float maxHeight) {
    assert(!inWindow_ && "EndWindow() was not called before BeginWindow()!");

    inWindow_ = true;
    is3DWindow_ = false;
    currentWindowId_ = HashId(title);
    currentWindowWidth_ = width;
    currentRotation_ = rotationRad;
    currentMaxHeight_ = maxHeight;

    auto [it, inserted] = windows_.try_emplace(currentWindowId_);
    currentWindow_ = &it->second;
    if (inserted) {
        currentWindow_->pos = defaultPos;
    }

    const bool noTitleBar = HasFlag(flags, MyGuiWindowFlags::NoTitleBar);
    const bool noBorder = HasFlag(flags, MyGuiWindowFlags::NoBorder);
    const bool noBackground = HasFlag(flags, MyGuiWindowFlags::NoBackground);
    const bool noMove = HasFlag(flags, MyGuiWindowFlags::NoMove);

    const float headerOffset = noTitleBar ? 0.0f : kTitleBarHeight;
    currentHeaderOffset_ = headerOffset;
    const float totalHeight = currentWindow_->isCollapsed ? kTitleBarHeight : currentWindow_->lastHeight;

    bool titleHovered = false;

    // --- タイトルバーのヒット判定（ドラッグ移動 ＆ 折りたたみ） ---
    if (!noTitleBar) {
        titleHovered = IsLocalRectHovered({ 0.0f, 0.0f }, { width, kTitleBarHeight }, false);
        bool collapseBtnHovered = IsLocalRectHovered({ 0.0f, 0.0f }, { kTitleBarHeight, kTitleBarHeight }, false);

        if (titleHovered) {
            wantCaptureMouse_ = true;
            if (input_.mouseTriggered) {
                if (collapseBtnHovered) {
                    currentWindow_->isCollapsed = !currentWindow_->isCollapsed;
                }
                else if (!noMove && activeWidgetId_ == 0) {
                    currentWindow_->isDragging = true;
                    currentWindow_->dragOffset = {
                        input_.mousePos.x - currentWindow_->pos.x,
                        input_.mousePos.y - currentWindow_->pos.y
                    };
                }
            }
        }
    }
    else {
        currentWindow_->isCollapsed = false;
        // タイトルバー無しでも NoMove でなければ、ウィンドウ全体の空きスペースでドラッグ移動可能にする
        if (!noMove && IsLocalRectHovered({ 0.0f, 0.0f }, { width, totalHeight }, false)) {
            wantCaptureMouse_ = true;
            if (input_.mouseTriggered && activeWidgetId_ == 0) {
                currentWindow_->isDragging = true;
                currentWindow_->dragOffset = {
                    input_.mousePos.x - currentWindow_->pos.x,
                    input_.mousePos.y - currentWindow_->pos.y
                };
            }
        }
    }

    // --- ウィンドウ全体のホバー ＆ マウスホイールスクロール ---
    currentWindow_->isHovered = false;
    if (!currentWindow_->isCollapsed && IsLocalRectHovered({ 0.0f, 0.0f }, { width, totalHeight }, false)) {
        wantCaptureMouse_ = true;
        currentWindow_->isHovered = true;
        if (input_.wheelDelta != 0.0f) {
            float maxScroll = (std::max)(0.0f, currentWindow_->contentHeight - totalHeight);
            currentWindow_->scrollY = std::clamp(currentWindow_->scrollY - input_.wheelDelta * 32.0f, 0.0f, maxScroll);
            currentWindow_->autoScroll = (currentWindow_->scrollY >= maxScroll - 2.0f);
        }
    }

    // --- ウィンドウ背景パネルの描画 ---
    if (!noBackground && !currentWindow_->isCollapsed) {
        UiQuadStyle bgStyle{};
        bgStyle.color = theme_.windowBgTop;
        bgStyle.colorBottom = theme_.windowBgBottom;
        bgStyle.borderColor = theme_.windowBorder;
        bgStyle.cornerRadius = theme_.windowCornerRadius;
        bgStyle.borderWidth = noBorder ? 0.0f : theme_.windowBorderWidth;
        bgStyle.textureIndex = theme_.windowBgTexture;
        DrawPanelQuad({ 0.0f, 0.0f }, { width, totalHeight }, bgStyle, 0, false);
    }

    if (!noBackground && !currentWindow_->isCollapsed && theme_.windowBgTexture != UINT32_MAX) {
        float contentTop = headerOffset + 4.0f;
        float contentHeight = totalHeight - contentTop - 4.0f;
        if (contentHeight > 0.0f) {
            UiQuadStyle plateStyle{};
            plateStyle.color = { 0.04f, 0.05f, 0.08f, 0.72f };
            plateStyle.borderWidth = 0.0f;
            plateStyle.cornerRadius = (std::max)(0.0f, theme_.windowCornerRadius - 2.0f);
            DrawPanelQuad({ 4.0f, contentTop }, { width - 8.0f, contentHeight }, plateStyle, 0, false);
        }
    }

    // --- タイトルバーの描画 ---
    if (!noTitleBar) {
        UiQuadStyle titleStyle{};
        titleStyle.color = (titleHovered || currentWindow_->isDragging) ? theme_.titleBarActive : theme_.titleBarBgTop;
        titleStyle.colorBottom = (titleHovered || currentWindow_->isDragging) ? theme_.titleBarActive : theme_.titleBarBgBottom;
        titleStyle.borderColor = theme_.windowBorder;
        titleStyle.cornerRadius = theme_.windowCornerRadius;
        titleStyle.borderWidth = (!noBorder && currentWindow_->isCollapsed) ? theme_.windowBorderWidth : 0.0f;
        DrawPanelQuad({ 0.0f, 0.0f }, { width, kTitleBarHeight }, titleStyle, 1, false);

        std::string headerText = (currentWindow_->isCollapsed ? "▶ " : "▼ ") + title;
        TextDrawStyle textStyle{};
        textStyle.color = theme_.textColor;
        textStyle.outlineColor = theme_.textOutlineColor;
        textStyle.outlineWidth = theme_.textOutlineWidth;
        DrawPanelText(headerText, { 8.0f, 5.0f }, kFontSize, textStyle, TextAlign::Left, 2, false);
    }

    cursorY_ = headerOffset + kPadding;
    cursorX_ = kPadding;
    prevItemEndX_ = kPadding;
    prevItemTopY_ = 0.0f;
    prevItemBottomY_ = 0.0f;
    isSameLine_ = false;
    return !currentWindow_->isCollapsed;
}

bool MyGui::BeginWindow3D(
    const std::string& title,
    const WorldTransform& worldTransform,
    float widthPx,
    float pixelScale,
    MyGuiWindowFlags flags) {
    return BeginWindow3D(title, worldTransform.GetMatWorld(), widthPx, pixelScale, flags);
}

bool MyGui::BeginWindow3D(
    const std::string& title,
    const Matrix4x4& worldMatrix,
    float widthPx,
    float pixelScale,
    MyGuiWindowFlags flags) {
    assert(!inWindow_ && "EndWindow() was not called before BeginWindow3D()!");

    inWindow_ = true;
    is3DWindow_ = true;
    currentWindowId_ = HashId(title + "_3D");
    currentWindowWidth_ = widthPx;
    currentRotation_ = 0.0f;
    currentMaxHeight_ = 0.0f;
    currentWorldMatrix_ = worldMatrix;
    currentPixelScale_ = pixelScale;

    auto [it, inserted] = windows_.try_emplace(currentWindowId_);
    currentWindow_ = &it->second;

    const bool noTitleBar = HasFlag(flags, MyGuiWindowFlags::NoTitleBar);
    const bool noBorder = HasFlag(flags, MyGuiWindowFlags::NoBorder);
    const bool noBackground = HasFlag(flags, MyGuiWindowFlags::NoBackground);

    if (noTitleBar) {
        currentWindow_->isCollapsed = false;
    }

    const float headerOffset = noTitleBar ? 0.0f : kTitleBarHeight;
    currentHeaderOffset_ = headerOffset;
    const float totalHeight = currentWindow_->isCollapsed ? kTitleBarHeight : currentWindow_->lastHeight;

    // --- マウス座標から 3D レイを生成し、パネル平面（ローカル Z = 0）との交点を計算 ---
    has3DMouseHit_ = false;
    cached3DLocalMouse_ = { -99999.0f, -99999.0f };

    if (input_.screenSize.x > 0.0f && input_.screenSize.y > 0.0f) {
        float ndcX = (input_.mousePos.x / input_.screenSize.x) * 2.0f - 1.0f;
        float ndcY = 1.0f - (input_.mousePos.y / input_.screenSize.y) * 2.0f;

        Matrix4x4 vp = Matrix4x4::Multiply(input_.viewMatrix, input_.projectionMatrix);
        Matrix4x4 invVP = Matrix4x4::Inverse(vp);

        Vector4 nearClip = Matrix4x4::Transform(invVP, { ndcX, ndcY, 0.0f, 1.0f });
        Vector4 farClip = Matrix4x4::Transform(invVP, { ndcX, ndcY, 1.0f, 1.0f });

        if (std::abs(nearClip.w) > 1e-6f && std::abs(farClip.w) > 1e-6f) {
            Vector3 worldNear = { nearClip.x / nearClip.w, nearClip.y / nearClip.w, nearClip.z / nearClip.w };
            Vector3 worldFar = { farClip.x / farClip.w,   farClip.y / farClip.w,   farClip.z / farClip.w };

            Matrix4x4 invWorld = Matrix4x4::Inverse(worldMatrix);
            Vector3 localNear = Matrix4x4::Transform(worldNear, invWorld);
            Vector3 localFar = Matrix4x4::Transform(worldFar, invWorld);

            Vector3 localDir = {
                localFar.x - localNear.x,
                localFar.y - localNear.y,
                localFar.z - localNear.z
            };

            if (std::abs(localDir.z) > 1e-6f) {
                float t = -localNear.z / localDir.z;
                if (t > 0.0f) {
                    float hitWorldX = localNear.x + localDir.x * t;
                    float hitWorldY = localNear.y + localDir.y * t;

                    float pxX = (hitWorldX / pixelScale) + (widthPx * 0.5f);
                    float pxY = (totalHeight * 0.5f) - (hitWorldY / pixelScale);

                    has3DMouseHit_ = true;
                    cached3DLocalMouse_ = { pxX, pxY };
                }
            }
        }
    }

    // --- タイトルバーのヒット判定 ---
    bool titleHovered = false;
    if (!noTitleBar) {
        titleHovered = IsLocalRectHovered({ 0.0f, 0.0f }, { widthPx, kTitleBarHeight }, false);
        if (titleHovered) {
            wantCaptureMouse_ = true;
            if (input_.mouseTriggered && activeWidgetId_ == 0) {
                currentWindow_->isCollapsed = !currentWindow_->isCollapsed;
            }
        }
    }

    // --- ウィンドウ背景パネルの描画 ---
    if (!noBackground && !currentWindow_->isCollapsed) {
        if (IsLocalRectHovered({ 0.0f, 0.0f }, { widthPx, totalHeight }, false)) {
            wantCaptureMouse_ = true;
        }

        UiQuadStyle bgStyle{};
        bgStyle.color = theme_.windowBgTop;
        bgStyle.colorBottom = theme_.windowBgBottom;
        bgStyle.borderColor = theme_.windowBorder;
        bgStyle.cornerRadius = theme_.windowCornerRadius;
        bgStyle.borderWidth = noBorder ? 0.0f : theme_.windowBorderWidth;
        bgStyle.textureIndex = theme_.windowBgTexture;
        DrawPanelQuad({ 0.0f, 0.0f }, { widthPx, totalHeight }, bgStyle, 0, false);
    }

    if (!noBackground && !currentWindow_->isCollapsed && theme_.windowBgTexture != UINT32_MAX) {
        float contentTop = headerOffset + 4.0f;
        float contentHeight = totalHeight - contentTop - 4.0f;
        if (contentHeight > 0.0f) {
            UiQuadStyle plateStyle{};
            plateStyle.color = { 0.04f, 0.05f, 0.08f, 0.72f };
            plateStyle.borderWidth = 0.0f;
            plateStyle.cornerRadius = (std::max)(0.0f, theme_.windowCornerRadius - 2.0f);
            DrawPanelQuad({ 4.0f, contentTop }, { widthPx - 8.0f, contentHeight }, plateStyle, 0, false);
        }
    }

    // --- タイトルバーの描画 ---
    if (!noTitleBar) {
        UiQuadStyle titleStyle{};
        titleStyle.color = titleHovered ? theme_.titleBarActive : theme_.titleBarBgTop;
        titleStyle.colorBottom = titleHovered ? theme_.titleBarActive : theme_.titleBarBgBottom;
        titleStyle.borderColor = theme_.windowBorder;
        titleStyle.cornerRadius = theme_.windowCornerRadius;
        titleStyle.borderWidth = (!noBorder && currentWindow_->isCollapsed) ? theme_.windowBorderWidth : 0.0f;
        DrawPanelQuad({ 0.0f, 0.0f }, { widthPx, kTitleBarHeight }, titleStyle, 1, false);

        std::string headerText = (currentWindow_->isCollapsed ? "▶ " : "▼ ") + title;
        TextDrawStyle textStyle{};
        textStyle.color = theme_.textColor;
        textStyle.outlineColor = theme_.textOutlineColor;
        textStyle.outlineWidth = theme_.textOutlineWidth;
        DrawPanelText(headerText, { 8.0f, 5.0f }, kFontSize, textStyle, TextAlign::Left, 2, false);
    }

    cursorY_ = headerOffset + kPadding;
    cursorX_ = kPadding;
    prevItemEndX_ = kPadding;
    prevItemTopY_ = 0.0f;
    prevItemBottomY_ = 0.0f;
    isSameLine_ = false;
    return !currentWindow_->isCollapsed;
}

void MyGui::EndWindow() {
    if (!inWindow_) return;

    // 1. 先にウィンドウ高さを確定させる（遅延ポップアップの描画前に確定するため絶対に伸びない）
    if (!currentWindow_->isCollapsed) {
        float rawHeight = (prevItemBottomY_ > 0.0f) ? (prevItemBottomY_ + kPadding) : (cursorY_ + kPadding);
        currentWindow_->contentHeight = rawHeight;

        if (!is3DWindow_ && currentMaxHeight_ > 0.0f) {
            currentWindow_->lastHeight = (std::min)(currentWindow_->contentHeight, currentMaxHeight_);
        }
        else {
            currentWindow_->lastHeight = currentWindow_->contentHeight;
        }

        float maxScroll = (std::max)(0.0f, currentWindow_->contentHeight - currentWindow_->lastHeight);
        currentWindow_->scrollY = std::clamp(currentWindow_->scrollY, 0.0f, maxScroll);
    }

    // 2. 高さ確定後に、開いている Combo 等のポップアップを最前面（非スクロール）で描画
    for (const auto& q : popupQuads_) {
        DrawPanelQuad(q.localPos, q.size, q.style, 20, false);
    }
    for (const auto& t : popupTexts_) {
        DrawPanelText(t.text, t.localPos, t.fontSize, t.style, t.align, 21, false);
    }
    popupQuads_.clear();
    popupTexts_.clear();

    inWindow_ = false;
    is3DWindow_ = false;
    currentWindow_ = nullptr;
}

Vector2 MyGui::GetCursorPos() const {
    return isSameLine_ ? Vector2{ cursorX_, prevItemTopY_ } : Vector2{ kPadding, cursorY_ };
}

void MyGui::AdvanceCursor(float itemWidth, float itemHeight) {
    Vector2 start = GetCursorPos();

    prevItemEndX_ = start.x + itemWidth;
    prevItemTopY_ = start.y;
    prevItemBottomY_ = (std::max)(isSameLine_ ? prevItemBottomY_ : 0.0f, start.y + itemHeight);

    cursorY_ = prevItemBottomY_ + kItemSpacing;
    cursorX_ = kPadding;
    isSameLine_ = false;
}

void MyGui::SameLine(float offsetFromStartX, float spacing) {
    if (!inWindow_ || currentWindow_->isCollapsed) return;
    isSameLine_ = true;
    float gap = (spacing < 0.0f) ? kItemSpacing : spacing;
    if (offsetFromStartX > 0.0f) {
        cursorX_ = kPadding + offsetFromStartX;
    }
    else {
        cursorX_ = prevItemEndX_ + gap;
    }
}

void MyGui::Text(const std::string& textStr, const Vector4& color) {
    if (!inWindow_ || currentWindow_->isCollapsed) return;

    auto* text = DrawManager::GetInstance()->GetTextDrawer();
    Vector2 pos = GetCursorPos();

    TextDrawStyle style{};
    style.color = (color.w < 0.0f) ? theme_.textColor : color;
    style.outlineColor = theme_.textOutlineColor;
    style.outlineWidth = theme_.textOutlineWidth;

    DrawPanelText(textStr, pos, kFontSize, style, TextAlign::Left, 2);

    int lines = 1;
    for (char c : textStr) {
        if (c == '\n') ++lines;
    }
    float w = text->MeasureTextWidth(textStr, kFontSize);
    float h = (kFontSize * 1.2f) * lines;
    AdvanceCursor(w, h);
}

void MyGui::SetScrollToBottom(bool autoFollowOnly) {
    if (!inWindow_ || currentWindow_->isCollapsed)return;
    if (!autoFollowOnly || currentWindow_->autoScroll) {
        currentWindow_->scrollY = 9999999.0f;
        currentWindow_->autoScroll = true;
    }
}

bool MyGui::IsWindowHovered()const {
    if (!inWindow_ || !currentWindow_)return false;
    return currentWindow_->isHovered;
}

Vector2 MyGui::GetWindowPos() const {
    if (!inWindow_ || !currentWindow_) return { 0.0f, 0.0f };
    return currentWindow_->pos;
}

void MyGui::SetWindowPos(const Vector2& pos) {
    if (!inWindow_ || !currentWindow_) return;
    currentWindow_->pos = pos;
}

void MyGui::TextLinesClipped(const std::vector<std::pair<std::string, Vector4>>& lines) {
    if (!inWindow_ || currentWindow_->isCollapsed || lines.empty())return;

    const float lineHeight = kFontSize * 1.2f;
    const float stepY = lineHeight + kItemSpacing;
    const float startY = cursorY_;
    const float scrollY = is3DWindow_ ? 0.0f : currentWindow_->scrollY;
    const float viewTop = currentHeaderOffset_;
    const float viewBottom = currentWindow_->lastHeight;

    // 画面に見えている範囲のみ計算する
    int firstIdx = (std::max)(0, static_cast<int>((scrollY + viewTop - startY) / stepY) - 1);
    int lastIdx = (std::min)(static_cast<int>(lines.size()) - 1, static_cast<int>((scrollY + viewBottom - startY) / stepY) + 1);

    TextDrawStyle style{};
    style.outlineColor = theme_.textOutlineColor;
    style.outlineWidth = theme_.textOutlineWidth;

    for (int i = firstIdx; i <= lastIdx; ++i) {
        float y = startY + i * stepY;
        style.color = (lines[i].second.w < 0.0f) ? theme_.textColor : lines[i].second;
        DrawPanelText(lines[i].first, { kPadding, y }, kFontSize, style, TextAlign::Left, 2, true);
    }

    // 全行分の高さだけカーソルを一気に進めてスクロールバーの長さを維持
    float totalHeight = lines.size() * stepY - kItemSpacing;
    AdvanceCursor(currentWindowWidth_ - kPadding * 2.0f, totalHeight);
}

void MyGui::Separator() {
    if (!inWindow_ || currentWindow_->isCollapsed) return;

    isSameLine_ = false;
    float lineWidth = currentWindowWidth_ - kPadding * 2.0f;
    UiQuadStyle lineStyle{};
    lineStyle.color = theme_.windowBorder;
    lineStyle.borderWidth = 0.0f;
    lineStyle.cornerRadius = 0.0f;

    DrawPanelQuad({ kPadding, cursorY_ + 2.0f }, { lineWidth, 1.5f }, lineStyle, 1);
    AdvanceCursor(lineWidth, 6.0f);
}

bool MyGui::Button(const std::string& label, const Vector2& size) {
    if (!inWindow_ || currentWindow_->isCollapsed) return false;

    auto* text = DrawManager::GetInstance()->GetTextDrawer();
    uint32_t id = currentWindowId_ ^ HashId(label);
    Vector2 localPos = GetCursorPos();

    float btnW = size.x;
    if (size.x == 0.0f) {
        btnW = text->MeasureTextWidth(label, kFontSize) + 24.0f;
    }
    else if (size.x < 0.0f) {
        btnW = (currentWindowWidth_ - kPadding) - localPos.x;
    }
    float btnH = (size.y <= 0.0f) ? 28.0f : size.y;

    bool hovered = IsLocalRectHovered(localPos, { btnW, btnH });
    bool clicked = false;

    if (hovered) {
        hoveredWidgetId_ = id;
        wantCaptureMouse_ = true;
        if (input_.mouseTriggered && activeWidgetId_ == 0) {
            activeWidgetId_ = id;
        }
    }

    if (activeWidgetId_ == id && input_.mouseReleased) {
        if (hovered) {
            clicked = true;
        }
        activeWidgetId_ = 0;
    }

    UiQuadStyle style{};
    if (activeWidgetId_ == id) {
        style.color = theme_.buttonActive;
        style.colorBottom = theme_.buttonActive;
    }
    else if (hovered) {
        style.color = theme_.buttonHovered;
        style.colorBottom = theme_.buttonHovered;
    }
    else {
        style.color = theme_.buttonNormalTop;
        style.colorBottom = theme_.buttonNormalBottom;
    }
    style.borderColor = theme_.windowBorder;
    style.cornerRadius = theme_.widgetCornerRadius;
    style.borderWidth = 1.0f;

    DrawPanelQuad(localPos, { btnW, btnH }, style, 1);

    TextDrawStyle textStyle{};
    textStyle.color = theme_.textColor;
    textStyle.outlineColor = theme_.textOutlineColor;
    textStyle.outlineWidth = theme_.textOutlineWidth;
    DrawPanelText(label, { localPos.x + btnW * 0.5f, localPos.y + (btnH - kFontSize) * 0.5f }, kFontSize, textStyle, TextAlign::Center, 2);

    AdvanceCursor(btnW, btnH);
    return clicked;
}

bool MyGui::Checkbox(const std::string& label, bool* value) {
    if (!inWindow_ || currentWindow_->isCollapsed || !value) return false;

    auto* text = DrawManager::GetInstance()->GetTextDrawer();
    uint32_t id = currentWindowId_ ^ HashId(label);
    float boxSize = 20.0f;
    float labelGap = 8.0f;
    float hitW = boxSize + labelGap + text->MeasureTextWidth(label, kFontSize);

    Vector2 localPos = GetCursorPos();
    bool hovered = IsLocalRectHovered(localPos, { hitW, boxSize });
    bool changed = false;

    if (hovered) {
        hoveredWidgetId_ = id;
        wantCaptureMouse_ = true;
        if (input_.mouseTriggered && activeWidgetId_ == 0) {
            activeWidgetId_ = id;
        }
    }

    if (activeWidgetId_ == id && input_.mouseReleased) {
        if (hovered) {
            *value = !(*value);
            changed = true;
        }
        activeWidgetId_ = 0;
    }

    UiQuadStyle boxStyle{};
    boxStyle.color = hovered ? theme_.buttonHovered : theme_.sliderTrack;
    boxStyle.borderColor = theme_.windowBorder;
    boxStyle.cornerRadius = theme_.widgetCornerRadius;
    boxStyle.borderWidth = 1.2f;
    DrawPanelQuad(localPos, { boxSize, boxSize }, boxStyle, 1);

    if (*value) {
        UiQuadStyle checkStyle{};
        checkStyle.color = theme_.sliderFill;
        checkStyle.borderWidth = 0.0f;
        checkStyle.cornerRadius = (std::max)(0.0f, theme_.widgetCornerRadius - 1.0f);
        DrawPanelQuad({ localPos.x + 4.0f, localPos.y + 4.0f }, { boxSize - 8.0f, boxSize - 8.0f }, checkStyle, 2);
    }

    TextDrawStyle textStyle{};
    textStyle.color = theme_.textColor;
    textStyle.outlineColor = theme_.textOutlineColor;
    textStyle.outlineWidth = theme_.textOutlineWidth;
    DrawPanelText(label, { localPos.x + boxSize + labelGap, localPos.y + 1.0f }, kFontSize, textStyle, TextAlign::Left, 2);

    AdvanceCursor(hitW, boxSize);
    return changed;
}

bool MyGui::SliderFloat(const std::string& label, float* value, float minVal, float maxVal, const char* format) {
    if (!inWindow_ || currentWindow_->isCollapsed || !value) return false;

    uint32_t id = currentWindowId_ ^ HashId(label);
    Vector2 trackLocalPos = GetCursorPos();
    float totalW = (currentWindowWidth_ - kPadding) - trackLocalPos.x;
    float trackW = totalW * 0.56f;
    float trackH = 22.0f;

    bool hovered = IsLocalRectHovered(trackLocalPos, { trackW, trackH });
    bool changed = false;

    if (hovered) {
        hoveredWidgetId_ = id;
        wantCaptureMouse_ = true;
        if (input_.mouseTriggered && activeWidgetId_ == 0) {
            activeWidgetId_ = id;
        }
    }

    if (activeWidgetId_ == id) {
        wantCaptureMouse_ = true;
        if (input_.mouseDown) {
            Vector2 localMouse = GetCurrentWindowLocalMouse();
            float t = std::clamp((localMouse.x - trackLocalPos.x) / trackW, 0.0f, 1.0f);
            float newValue = minVal + (maxVal - minVal) * t;
            if (newValue != *value) {
                *value = newValue;
                changed = true;
            }
        }
        else {
            activeWidgetId_ = 0;
        }
    }

    float ratio = (maxVal > minVal) ? std::clamp((*value - minVal) / (maxVal - minVal), 0.0f, 1.0f) : 0.0f;

    UiQuadStyle trackStyle{};
    trackStyle.color = theme_.sliderTrack;
    trackStyle.borderColor = theme_.windowBorder;
    trackStyle.cornerRadius = theme_.widgetCornerRadius;
    trackStyle.borderWidth = 1.0f;
    DrawPanelQuad(trackLocalPos, { trackW, trackH }, trackStyle, 1);

    if (ratio > 0.005f) {
        UiQuadStyle fillStyle{};
        fillStyle.color = theme_.sliderFill;
        fillStyle.borderWidth = 0.0f;
        fillStyle.cornerRadius = (std::max)(0.0f, theme_.widgetCornerRadius - 1.0f);
        DrawPanelQuad({ trackLocalPos.x + 2.0f, trackLocalPos.y + 2.0f }, { (trackW - 4.0f) * ratio, trackH - 4.0f }, fillStyle, 2);
    }

    float grabW = 8.0f;
    float grabX = trackLocalPos.x + (trackW - grabW) * ratio;
    UiQuadStyle grabStyle{};
    grabStyle.color = theme_.sliderGrab;
    grabStyle.borderWidth = 0.0f;
    grabStyle.cornerRadius = (std::max)(0.0f, theme_.widgetCornerRadius - 2.0f);
    DrawPanelQuad({ grabX, trackLocalPos.y + 1.0f }, { grabW, trackH - 2.0f }, grabStyle, 2);

    TextDrawStyle textStyle{};
    textStyle.color = theme_.textColor;
    textStyle.outlineColor = theme_.textOutlineColor;
    textStyle.outlineWidth = theme_.textOutlineWidth;

    char valBuf[64];
    std::snprintf(valBuf, sizeof(valBuf), format, *value);
    DrawPanelText(valBuf, { trackLocalPos.x + trackW * 0.5f, trackLocalPos.y + 2.0f }, 15.0f, textStyle, TextAlign::Center, 3);
    DrawPanelText(label, { trackLocalPos.x + trackW + 8.0f, trackLocalPos.y + 2.0f }, kFontSize, textStyle, TextAlign::Left, 2);

    AdvanceCursor(totalW, trackH);
    return changed;
}

void MyGui::ProgressBar(float fraction, const std::string& overlayText, float height) {
    if (!inWindow_ || currentWindow_->isCollapsed) return;

    Vector2 localPos = GetCursorPos();
    float barW = (currentWindowWidth_ - kPadding) - localPos.x;
    float ratio = std::clamp(fraction, 0.0f, 1.0f);

    UiQuadStyle bgStyle{};
    bgStyle.color = theme_.sliderTrack;
    bgStyle.borderColor = theme_.windowBorder;
    bgStyle.cornerRadius = theme_.widgetCornerRadius;
    bgStyle.borderWidth = 1.0f;
    DrawPanelQuad(localPos, { barW, height }, bgStyle, 1);

    if (ratio > 0.005f) {
        UiQuadStyle fillStyle{};
        fillStyle.color = theme_.sliderFill;
        fillStyle.borderWidth = 0.0f;
        fillStyle.cornerRadius = (std::max)(0.0f, theme_.widgetCornerRadius - 1.0f);
        DrawPanelQuad({ localPos.x + 2.0f, localPos.y + 2.0f }, { (barW - 4.0f) * ratio, height - 4.0f }, fillStyle, 2);
    }

    if (!overlayText.empty()) {
        TextDrawStyle textStyle{};
        textStyle.color = theme_.textColor;
        textStyle.outlineColor = theme_.textOutlineColor;
        textStyle.outlineWidth = theme_.textOutlineWidth;
        DrawPanelText(overlayText, { localPos.x + barW * 0.5f, localPos.y + (height - 15.0f) * 0.5f }, 15.0f, textStyle, TextAlign::Center, 3);
    }

    AdvanceCursor(barW, height);
}

bool MyGui::CollapsingHeader(const std::string& label, bool defaultOpen) {
    if (!inWindow_ || currentWindow_->isCollapsed) return false;

    isSameLine_ = false;
    uint32_t id = currentWindowId_ ^ HashId("Header_" + label);
    auto [it, inserted] = openStates_.try_emplace(id, defaultOpen);
    bool& isOpen = it->second;

    float headerW = currentWindowWidth_ - kPadding * 2.0f;
    float headerH = 26.0f;
    Vector2 localPos = { kPadding, cursorY_ };

    bool hovered = IsLocalRectHovered(localPos, { headerW, headerH });
    if (hovered) {
        wantCaptureMouse_ = true;
        if (input_.mouseTriggered && activeWidgetId_ == 0) {
            activeWidgetId_ = id;
        }
    }
    if (activeWidgetId_ == id && input_.mouseReleased) {
        if (hovered) {
            isOpen = !isOpen;
        }
        activeWidgetId_ = 0;
    }

    UiQuadStyle style{};
    style.color = hovered ? theme_.buttonHovered : theme_.titleBarBgTop;
    style.colorBottom = hovered ? theme_.buttonHovered : theme_.titleBarBgBottom;
    style.borderColor = theme_.windowBorder;
    style.cornerRadius = theme_.widgetCornerRadius;
    style.borderWidth = 1.0f;
    DrawPanelQuad(localPos, { headerW, headerH }, style, 1);

    TextDrawStyle textStyle{};
    textStyle.color = theme_.textColor;
    textStyle.outlineColor = theme_.textOutlineColor;
    textStyle.outlineWidth = theme_.textOutlineWidth;
    std::string display = (isOpen ? "▼ " : "▶ ") + label;
    DrawPanelText(display, { localPos.x + 8.0f, localPos.y + (headerH - kFontSize) * 0.5f }, kFontSize, textStyle, TextAlign::Left, 2);

    AdvanceCursor(headerW, headerH);
    return isOpen;
}

bool MyGui::SliderInt(const std::string& label, int* value, int minVal, int maxVal) {
    if (!inWindow_ || currentWindow_->isCollapsed || !value) return false;

    uint32_t id = currentWindowId_ ^ HashId(label);
    Vector2 trackPos = GetCursorPos();
    float totalW = (currentWindowWidth_ - kPadding) - trackPos.x;
    float trackW = totalW * 0.55f;
    float trackH = 22.0f;

    bool hovered = IsLocalRectHovered(trackPos, { trackW, trackH });
    bool changed = false;
    if (hovered) {
        wantCaptureMouse_ = true;
        if (input_.mouseTriggered && activeWidgetId_ == 0) activeWidgetId_ = id;
    }
    if (activeWidgetId_ == id) {
        wantCaptureMouse_ = true;
        if (input_.mouseDown && maxVal > minVal) {
            Vector2 m = GetCurrentWindowLocalMouse();
            float t = std::clamp((m.x - trackPos.x) / trackW, 0.0f, 1.0f);
            int newVal = minVal + static_cast<int>(std::round(t * (maxVal - minVal)));
            if (newVal != *value) {
                *value = newVal;
                changed = true;
            }
        }
        else {
            activeWidgetId_ = 0;
        }
    }

    float ratio = (maxVal > minVal) ? std::clamp(static_cast<float>(*value - minVal) / (maxVal - minVal), 0.0f, 1.0f) : 0.0f;

    UiQuadStyle trackStyle{};
    trackStyle.color = theme_.sliderTrack;
    trackStyle.borderColor = theme_.windowBorder;
    trackStyle.cornerRadius = theme_.widgetCornerRadius;
    trackStyle.borderWidth = 1.0f;
    DrawPanelQuad(trackPos, { trackW, trackH }, trackStyle, 1);

    if (ratio > 0.005f) {
        UiQuadStyle fillStyle{};
        fillStyle.color = theme_.sliderFill;
        fillStyle.borderWidth = 0.0f;
        fillStyle.cornerRadius = (std::max)(0.0f, theme_.widgetCornerRadius - 1.0f);
        DrawPanelQuad({ trackPos.x + 2.0f, trackPos.y + 2.0f }, { (trackW - 4.0f) * ratio, trackH - 4.0f }, fillStyle, 2);
    }

    TextDrawStyle textStyle{};
    textStyle.color = theme_.textColor;
    textStyle.outlineColor = theme_.textOutlineColor;
    textStyle.outlineWidth = theme_.textOutlineWidth;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%d", *value);
    DrawPanelText(buf, { trackPos.x + trackW * 0.5f, trackPos.y + 2.0f }, 15.0f, textStyle, TextAlign::Center, 3);
    DrawPanelText(label, { trackPos.x + trackW + 8.0f, trackPos.y + 2.0f }, kFontSize, textStyle, TextAlign::Left, 2);

    AdvanceCursor(totalW, trackH);
    return changed;
}

bool MyGui::DragFloat(const std::string& label, float* value, float speed, float minVal, float maxVal, const char* format) {
    if (!inWindow_ || currentWindow_->isCollapsed || !value) return false;

    uint32_t id = currentWindowId_ ^ HashId(label);
    Vector2 boxPos = GetCursorPos();
    float totalW = (currentWindowWidth_ - kPadding) - boxPos.x;
    float boxW = totalW * 0.55f;
    float boxH = 22.0f;

    bool hovered = IsLocalRectHovered(boxPos, { boxW, boxH });
    bool changed = false;

    if (hovered) {
        wantCaptureMouse_ = true;
        if (input_.mouseTriggered && activeWidgetId_ == 0) {
            activeWidgetId_ = id;
            dragStartMouseX_ = GetCurrentWindowLocalMouse().x;
            dragStartValue_ = *value;
        }
    }
    if (activeWidgetId_ == id) {
        wantCaptureMouse_ = true;
        if (input_.mouseDown) {
            float deltaPx = GetCurrentWindowLocalMouse().x - dragStartMouseX_;
            float newVal = dragStartValue_ + deltaPx * speed;
            if (maxVal > minVal) {
                newVal = std::clamp(newVal, minVal, maxVal);
            }
            if (newVal != *value) {
                *value = newVal;
                changed = true;
            }
        }
        else {
            activeWidgetId_ = 0;
        }
    }

    UiQuadStyle boxStyle{};
    boxStyle.color = (activeWidgetId_ == id) ? theme_.buttonActive : (hovered ? theme_.buttonHovered : theme_.sliderTrack);
    boxStyle.borderColor = theme_.windowBorder;
    boxStyle.cornerRadius = theme_.widgetCornerRadius;
    boxStyle.borderWidth = 1.0f;
    DrawPanelQuad(boxPos, { boxW, boxH }, boxStyle, 1);

    TextDrawStyle textStyle{};
    textStyle.color = theme_.textColor;
    textStyle.outlineColor = theme_.textOutlineColor;
    textStyle.outlineWidth = theme_.textOutlineWidth;

    char valBuf[64];
    std::snprintf(valBuf, sizeof(valBuf), format, *value);
    DrawPanelText(valBuf, { boxPos.x + boxW * 0.5f, boxPos.y + 2.0f }, 15.0f, textStyle, TextAlign::Center, 2);
    DrawPanelText(label, { boxPos.x + boxW + 8.0f, boxPos.y + 2.0f }, kFontSize, textStyle, TextAlign::Left, 2);

    AdvanceCursor(totalW, boxH);
    return changed;
}

bool MyGui::DragFloat2(const std::string& label, float values[2], float speed, float minVal, float maxVal, const char* format) {
    bool c0 = DragFloat(label + " X", &values[0], speed, minVal, maxVal, format);
    bool c1 = DragFloat(label + " Y", &values[1], speed, minVal, maxVal, format);
    return c0 || c1;
}

bool MyGui::DragFloat3(const std::string& label, float values[3], float speed, float minVal, float maxVal, const char* format) {
    bool c0 = DragFloat(label + " X", &values[0], speed, minVal, maxVal, format);
    bool c1 = DragFloat(label + " Y", &values[1], speed, minVal, maxVal, format);
    bool c2 = DragFloat(label + " Z", &values[2], speed, minVal, maxVal, format);
    return c0 || c1 || c2;
}

bool MyGui::ColorEdit3(const std::string& label, float col[3], bool showPresets) {
    if (!inWindow_ || currentWindow_->isCollapsed || !col) return false;

    isSameLine_ = false;
    bool changed = false;
    float totalW = currentWindowWidth_ - kPadding * 2.0f;

    // 1. 現在色のプレビューチップ ＋ ラベル ＋ RGB開閉ボタン
    UiQuadStyle previewStyle{};
    previewStyle.color = { col[0], col[1], col[2], 1.0f };
    previewStyle.borderColor = theme_.windowBorder;
    previewStyle.cornerRadius = 3.0f;
    previewStyle.borderWidth = 1.2f;
    DrawPanelQuad({ kPadding, cursorY_ }, { 22.0f, 22.0f }, previewStyle, 1);

    TextDrawStyle textStyle{};
    textStyle.color = theme_.textColor;
    textStyle.outlineColor = theme_.textOutlineColor;
    textStyle.outlineWidth = theme_.textOutlineWidth;
    DrawPanelText(label, { kPadding + 30.0f, cursorY_ + 2.0f }, kFontSize, textStyle, TextAlign::Left, 2);

    uint32_t rgbToggleId = currentWindowId_ ^ HashId("ColorRGB_" + label);
    bool& showRgb = openStates_[rgbToggleId]; // デフォルト false

    Vector2 togglePos = { kPadding + totalW - 64.0f, cursorY_ };
    bool toggleHov = IsLocalRectHovered(togglePos, { 64.0f, 22.0f });
    if (toggleHov) {
        wantCaptureMouse_ = true;
        if (input_.mouseTriggered && activeWidgetId_ == 0) {
            showRgb = !showRgb;
        }
    }
    UiQuadStyle tStyle{};
    tStyle.color = toggleHov ? theme_.buttonHovered : theme_.buttonNormalTop;
    tStyle.borderColor = theme_.windowBorder;
    tStyle.cornerRadius = 3.0f;
    tStyle.borderWidth = 1.0f;
    DrawPanelQuad(togglePos, { 64.0f, 22.0f }, tStyle, 1);
    DrawPanelText(showRgb ? "RGB ▲" : "RGB ▼", { togglePos.x + 32.0f, togglePos.y + 3.0f }, 13.0f, textStyle, TextAlign::Center, 2);

    AdvanceCursor(totalW, 22.0f);

    // 2. ワンクリック髪色パレット
    if (showPresets) {
        struct PresetColor { float r, g, b; };
        static const PresetColor kHairPresets[] = {
            { 0.06f, 0.06f, 0.08f }, // Black
            { 0.32f, 0.18f, 0.10f }, // Brown
            { 0.88f, 0.74f, 0.36f }, // Blonde
            { 0.82f, 0.85f, 0.90f }, // Silver
            { 0.92f, 0.56f, 0.66f }, // Sakura
            { 0.14f, 0.24f, 0.48f }, // Indigo
        };
        float chipW = 36.0f;
        float chipH = 18.0f;
        for (int i = 0; i < 6; ++i) {
            Vector2 chipPos = { kPadding + i * (chipW + 8.0f), cursorY_ };
            uint32_t chipId = currentWindowId_ ^ HashId(label + "_preset_" + std::to_string(i));
            bool hov = IsLocalRectHovered(chipPos, { chipW, chipH });
            if (hov) {
                wantCaptureMouse_ = true;
                if (input_.mouseTriggered && activeWidgetId_ == 0) activeWidgetId_ = chipId;
            }
            if (activeWidgetId_ == chipId && input_.mouseReleased) {
                if (hov) {
                    col[0] = kHairPresets[i].r;
                    col[1] = kHairPresets[i].g;
                    col[2] = kHairPresets[i].b;
                    changed = true;
                }
                activeWidgetId_ = 0;
            }
            UiQuadStyle cs{};
            cs.color = { kHairPresets[i].r, kHairPresets[i].g, kHairPresets[i].b, 1.0f };
            cs.borderColor = hov ? Vector4{ 1.0f, 1.0f, 1.0f, 1.0f } : theme_.windowBorder;
            cs.cornerRadius = 3.0f;
            cs.borderWidth = hov ? 1.8f : 1.0f;
            DrawPanelQuad(chipPos, { chipW, chipH }, cs, 1);
        }
        AdvanceCursor(totalW, chipH);
    }

    // 3. RGB スライダー（「RGB ▼」を押したときだけ展開）
    if (showRgb) {
        if (SliderFloat(label + " R", &col[0], 0.0f, 1.0f, "%.2f")) changed = true;
        if (SliderFloat(label + " G", &col[1], 0.0f, 1.0f, "%.2f")) changed = true;
        if (SliderFloat(label + " B", &col[2], 0.0f, 1.0f, "%.2f")) changed = true;
    }

    return changed;
}

bool MyGui::Combo(const std::string& label, int* currentItem, const std::vector<std::string>& items) {
    if (!inWindow_ || currentWindow_->isCollapsed || !currentItem || items.empty()) return false;

    uint32_t id = currentWindowId_ ^ HashId("Combo_" + label);
    Vector2 boxPos = GetCursorPos();
    float totalW = (currentWindowWidth_ - kPadding) - boxPos.x;
    float boxW = totalW * 0.58f;
    float boxH = 24.0f;

    bool boxHovered = IsLocalRectHovered(boxPos, { boxW, boxH });
    if (boxHovered) {
        wantCaptureMouse_ = true;
        if (input_.mouseTriggered && activeWidgetId_ == 0) {
            activeComboId_ = (activeComboId_ == id) ? 0 : id;
            isMouseConsumed_ = true;
        }
    }

    int safeIdx = std::clamp(*currentItem, 0, static_cast<int>(items.size()) - 1);
    bool isOpen = (activeComboId_ == id);

    UiQuadStyle boxStyle{};
    boxStyle.color = (boxHovered || isOpen) ? theme_.buttonHovered : theme_.buttonNormalTop;
    boxStyle.colorBottom = (boxHovered || isOpen) ? theme_.buttonHovered : theme_.buttonNormalBottom;
    boxStyle.borderColor = theme_.windowBorder;
    boxStyle.cornerRadius = theme_.widgetCornerRadius;
    boxStyle.borderWidth = 1.0f;
    DrawPanelQuad(boxPos, { boxW, boxH }, boxStyle, 1);

    TextDrawStyle textStyle{};
    textStyle.color = theme_.textColor;
    textStyle.outlineColor = theme_.textOutlineColor;
    textStyle.outlineWidth = theme_.textOutlineWidth;
    DrawPanelText(items[safeIdx] + (isOpen ? " ▲" : " ▼"), { boxPos.x + 8.0f, boxPos.y + 3.0f }, 15.0f, textStyle, TextAlign::Left, 2);
    DrawPanelText(label, { boxPos.x + boxW + 8.0f, boxPos.y + 3.0f }, kFontSize, textStyle, TextAlign::Left, 2);

    // コンボ本体1行分だけカーソルを進める（リスト展開でウィンドウを伸ばさない）
    AdvanceCursor(totalW, boxH);

    // --- 展開中のリストは EndWindow() 後の遅延描画キューへ積む ---
    bool changed = false;
    if (isOpen) {
        float scrollOffset = is3DWindow_ ? 0.0f : currentWindow_->scrollY;
        Vector2 listPos = { boxPos.x, (boxPos.y - scrollOffset) + boxH + 2.0f };
        Vector2 listSize = { boxW, boxH * static_cast<float>(items.size()) };
        bool listHovered = IsLocalRectHovered(listPos, listSize, false);

        if (listHovered) {
            wantCaptureMouse_ = true;
        }

        // コンボ本体でもリスト内でもない場所をクリックしたら即閉じる
        if (input_.mouseTriggered && !boxHovered && !listHovered) {
            activeComboId_ = 0;
            return false;
        }

        for (int i = 0; i < static_cast<int>(items.size()); ++i) {
            Vector2 itemPos = { listPos.x, listPos.y + i * boxH };
            bool itemHov = IsLocalRectHovered(itemPos, { boxW, boxH }, false);

            if (itemHov && input_.mouseTriggered) {
                *currentItem = i;
                changed = true;
                activeComboId_ = 0;
                isMouseConsumed_ = true;
            }

            UiQuadStyle itemStyle{};
            Vector4 bgCol = (i == safeIdx) ? theme_.buttonActive : (itemHov ? theme_.buttonHovered : theme_.windowBgTop);
            bgCol.w = 0.98f;
            itemStyle.color = bgCol;
            itemStyle.colorBottom = bgCol;
            itemStyle.borderColor = theme_.windowBorder;
            itemStyle.cornerRadius = 2.0f;
            itemStyle.borderWidth = 1.0f;

            popupQuads_.push_back({ itemPos, { boxW, boxH }, itemStyle });
            popupTexts_.push_back({ items[i], { itemPos.x + 8.0f, itemPos.y + 3.0f }, 15.0f, textStyle, TextAlign::Left });
        }
    }

    return changed;
}

void MyGui::Image(
    uint32_t textureIndex,
    const Vector2& size,
    const Vector4& tintColor,
    const Vector4& uvRect) {
    if (!inWindow_ || currentWindow_->isCollapsed || textureIndex == UINT32_MAX) return;

    Vector2 localPos = GetCursorPos();
    float imgW = (size.x <= 0.0f) ? ((currentWindowWidth_ - kPadding) - localPos.x) : size.x;
    float imgH = (size.y <= 0.0f) ? 100.0f : size.y;

    UiQuadStyle imgStyle{};
    imgStyle.color = tintColor;
    imgStyle.colorBottom = tintColor;
    imgStyle.borderColor = theme_.windowBorder;
    imgStyle.cornerRadius = theme_.widgetCornerRadius;
    imgStyle.borderWidth = 1.0f;
    imgStyle.textureIndex = textureIndex;
    imgStyle.uvRect = uvRect;

    DrawPanelQuad(localPos, { imgW, imgH }, imgStyle, 1);
    AdvanceCursor(imgW, imgH);
}

bool MyGui::ImageButton(
    const std::string& idStr,
    uint32_t textureIndex,
    const Vector2& size,
    const Vector4& tintColor,
    const Vector4& uvRect) {
    if (!inWindow_ || currentWindow_->isCollapsed || textureIndex == UINT32_MAX) return false;

    uint32_t id = currentWindowId_ ^ HashId("ImgBtn_" + idStr);
    Vector2 localPos = GetCursorPos();
    float imgW = (size.x <= 0.0f) ? 64.0f : size.x;
    float imgH = (size.y <= 0.0f) ? 64.0f : size.y;

    bool hovered = IsLocalRectHovered(localPos, { imgW, imgH });
    bool clicked = false;

    if (hovered) {
        hoveredWidgetId_ = id;
        wantCaptureMouse_ = true;
        if (input_.mouseTriggered && activeWidgetId_ == 0) {
            activeWidgetId_ = id;
        }
    }

    if (activeWidgetId_ == id && input_.mouseReleased) {
        if (hovered) {
            clicked = true;
        }
        activeWidgetId_ = 0;
    }

    Vector4 finalTint = tintColor;
    if (activeWidgetId_ == id) {
        finalTint.x *= 0.80f;
        finalTint.y *= 0.80f;
        finalTint.z *= 0.80f;
    }
    else if (hovered) {
        finalTint.x = (std::min)(1.0f, finalTint.x * 1.15f);
        finalTint.y = (std::min)(1.0f, finalTint.y * 1.15f);
        finalTint.z = (std::min)(1.0f, finalTint.z * 1.15f);
    }

    UiQuadStyle imgStyle{};
    imgStyle.color = finalTint;
    imgStyle.colorBottom = finalTint;
    imgStyle.borderColor = (activeWidgetId_ == id) ? theme_.buttonActive : (hovered ? theme_.buttonHovered : theme_.windowBorder);
    imgStyle.cornerRadius = theme_.widgetCornerRadius;
    imgStyle.borderWidth = hovered ? 2.0f : 1.0f;
    imgStyle.textureIndex = textureIndex;
    imgStyle.uvRect = uvRect;

    DrawPanelQuad(localPos, { imgW, imgH }, imgStyle, 1);
    AdvanceCursor(imgW, imgH);
    return clicked;
}

uint32_t MyGui::HashId(const std::string& str) const {
    uint32_t hash = 2166136261u;
    for (unsigned char c : str) {
        hash ^= c;
        hash *= 16777619u;
    }
    return hash;
}

Vector2 MyGui::GetCurrentWindowLocalMouse() const {
    if (is3DWindow_) {
        return cached3DLocalMouse_;
    }
    if (!currentWindow_) return input_.mousePos;

    float dx = input_.mousePos.x - currentWindow_->pos.x;
    float dy = input_.mousePos.y - currentWindow_->pos.y;
    if (std::abs(currentRotation_) < 1e-5f) {
        return { dx, dy };
    }

    float c = std::cos(-currentRotation_);
    float s = std::sin(-currentRotation_);
    return {
        dx * c - dy * s,
        dx * s + dy * c
    };
}

bool MyGui::IsLocalRectHovered(const Vector2& localPos, const Vector2& size, bool isScrollableContent) const {
    if (isMouseConsumed_) return false;
    if (is3DWindow_ && !has3DMouseHit_) {
        return false;
    }

    Vector2 rectPos = localPos;
    if (isScrollableContent && !is3DWindow_ && currentWindow_) {
        rectPos.y -= currentWindow_->scrollY;
        float viewTop = currentHeaderOffset_;
        float viewBottom = currentWindow_->lastHeight - 2.0f;
        if (rectPos.y < viewTop - 2.0f || rectPos.y + size.y > viewBottom + 2.0f) {
            return false;
        }
    }

    Vector2 m = GetCurrentWindowLocalMouse();
    return (m.x >= rectPos.x && m.x <= rectPos.x + size.x &&
        m.y >= rectPos.y && m.y <= rectPos.y + size.y);
}

Vector2 MyGui::WindowLocalToScreen2D(const Vector2& localPos) const {
    if (!currentWindow_) return localPos;

    if (std::abs(currentRotation_) < 1e-5f) {
        return {
            currentWindow_->pos.x + localPos.x,
            currentWindow_->pos.y + localPos.y
        };
    }

    float c = std::cos(currentRotation_);
    float s = std::sin(currentRotation_);
    return {
        currentWindow_->pos.x + (localPos.x * c - localPos.y * s),
        currentWindow_->pos.y + (localPos.x * s + localPos.y * c)
    };
}

Matrix4x4 MyGui::Make3DElementWorldMatrix(const Vector2& localTopLeft, float zOffset) const {
    float totalHeight = currentWindow_->isCollapsed ? kTitleBarHeight : currentWindow_->lastHeight;

    float worldX = (localTopLeft.x - currentWindowWidth_ * 0.5f) * currentPixelScale_;
    float worldY = (totalHeight * 0.5f - localTopLeft.y) * currentPixelScale_;

    Matrix4x4 localTrans = Matrix4x4::Make::Translate({ worldX, worldY, zOffset });
    return Matrix4x4::Multiply(localTrans, currentWorldMatrix_);
}

void MyGui::DrawPanelQuad(const Vector2& localPos, const Vector2& size, const UiQuadStyle& style, int layer, bool isScrollableContent) {
    Vector2 pos = localPos;
    if (isScrollableContent && !is3DWindow_ && currentWindow_) {
        pos.y -= currentWindow_->scrollY;
        float viewTop = currentHeaderOffset_;
        float viewBottom = currentWindow_->lastHeight - 2.0f;
        if (pos.y < viewTop - 2.0f || pos.y + size.y > viewBottom + 2.0f) {
            return;
        }
    }

    auto* quad = DrawManager::GetInstance()->GetQuadDrawer();
    if (!is3DWindow_) {
        quad->DrawQuad2D(WindowLocalToScreen2D(pos), size, style, currentRotation_, UiPivot::TopLeft, layer);
    }
    else {
        float zOffset = -0.002f * static_cast<float>(layer);
        Matrix4x4 elemWorld = Make3DElementWorldMatrix(pos, zOffset);

        UiQuadStyle style3D = style;
        style3D.cornerRadius *= currentPixelScale_;
        style3D.borderWidth *= currentPixelScale_;

        quad->DrawQuad3D(
            elemWorld,
            { size.x * currentPixelScale_, size.y * currentPixelScale_ },
            style3D,
            UiPivot::TopLeft,
            layer
        );
    }
}

void MyGui::DrawPanelText(const std::string& textStr, const Vector2& localPos, float fontSize, const TextDrawStyle& style, TextAlign align, int layer, bool isScrollableContent) {
    Vector2 pos = localPos;
    if (isScrollableContent && !is3DWindow_ && currentWindow_) {
        pos.y -= currentWindow_->scrollY;
        float viewTop = currentHeaderOffset_;
        float viewBottom = currentWindow_->lastHeight - 2.0f;
        if (pos.y < viewTop - 2.0f || pos.y + fontSize > viewBottom + 2.0f) {
            return;
        }
    }

    auto* text = DrawManager::GetInstance()->GetTextDrawer();
    if (!is3DWindow_) {
        text->DrawText2D(textStr, WindowLocalToScreen2D(pos), fontSize, style, currentRotation_, align);
    }
    else {
        float zOffset = -0.002f * static_cast<float>(layer);
        Vector2 baselineLocalPos = { pos.x, pos.y + fontSize * 0.8f };
        Matrix4x4 elemWorld = Make3DElementWorldMatrix(baselineLocalPos, zOffset);

        text->DrawText3D(
            textStr,
            elemWorld,
            fontSize * currentPixelScale_,
            style,
            align
        );
    }
}