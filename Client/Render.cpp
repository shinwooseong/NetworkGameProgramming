#include "Render.h"

#include "../Shared/GameState.h"
#include <algorithm>

namespace
{
    void DrawPausePanel(HDC dc, const RECT& rect)
    {
        const int width = rect.right - rect.left;
        const int height = rect.bottom - rect.top;
        CImage panel;
        if (FAILED(panel.Create(width, height, 24)))
            return;
        HDC panelDC = panel.GetDC();
        RECT area{0, 0, width, height};
        FillRect(panelDC, &area, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
        HPEN pen = CreatePen(PS_SOLID, 2, RGB(0, 0, 0));
        if (pen)
        {
            HGDIOBJ oldPen = SelectObject(panelDC, pen);
            HGDIOBJ oldBrush = SelectObject(panelDC, GetStockObject(NULL_BRUSH));
            Rectangle(panelDC, 1, 1, width - 1, height - 1);
            SelectObject(panelDC, oldBrush);
            SelectObject(panelDC, oldPen);
            DeleteObject(pen);
        }
        const BLENDFUNCTION blend{AC_SRC_OVER, 0, 128, 0};
        AlphaBlend(dc, rect.left, rect.top, width, height,
            panelDC, 0, 0, width, height, blend);
        panel.ReleaseDC();
    }
}

void Render::DrawBackground(
    HDC dc,
    CImage& image,
    int width,
    int height,
    float scrollOffset)
{
    if (image.IsNull() || width <= 0 || height <= 0)
        return;

    const int back_height = image.GetHeight();
    const int back_width = image.GetWidth();

    if (back_height <= 0 || back_width <= 0)
        return;

    int scrollY = static_cast<int>(scrollOffset) % back_height;

    if (scrollY > 0)
        scrollY -= back_height;

    for (int y = -back_height;
        y < height + back_height;
        y += back_height)
    {
        image.Draw(
            dc,
            0, y + scrollY, width, back_height,
            0, 0, back_width, back_height);
    }
}




void Render::DrawPlayer(HDC dc, CImage& image,
    float x, float y, int size, int hp, bool showSprite)
{
    const int displayHp = std::clamp(hp, 0, MAX_PLAYER_HP);
    if (showSprite && !image.IsNull())
    {
        image.Draw(dc, static_cast<int>(x), static_cast<int>(y),
            size, size, 0, 0, image.GetWidth(), image.GetHeight());
    }

    wchar_t text[50];
    swprintf_s(text, _countof(text), L"player hp : %d", displayHp);
    TextOutW(dc, static_cast<int>(x + size),
        static_cast<int>(y + size), text, lstrlenW(text));

    const int hpMargin = 5;
    const RECT barBackground = {
        static_cast<LONG>(x),
        static_cast<LONG>(y + size + hpMargin),
        static_cast<LONG>(x + size),
        static_cast<LONG>(y + size + hpMargin * 2)
    };

    HBRUSH backgroundBrush = CreateSolidBrush(RGB(100, 100, 100));
    FillRect(dc, &barBackground, backgroundBrush);
    DeleteObject(backgroundBrush);

    RECT hpBar = barBackground;
    hpBar.right = static_cast<LONG>(x + size * displayHp / MAX_PLAYER_HP);

    HBRUSH hpBrush = CreateSolidBrush(RGB(255, 0, 0));
    FillRect(dc, &hpBar, hpBrush);
    DeleteObject(hpBrush);
}


void Render::DrawEnemy(HDC dc, CImage& image,
    int imageWidth, int imageHeight,
    float x, float y, float size, int hp)
{
    if (!image.IsNull())
    {
        image.Draw(dc, static_cast<int>(x), static_cast<int>(y),
            static_cast<int>(size), static_cast<int>(size),
            0, 0, imageWidth, imageHeight);
    }

    wchar_t text[50];
    swprintf_s(text, _countof(text), L"enemy hp : %d", hp);
    TextOutW(dc, static_cast<int>(x + size),
        static_cast<int>(y + size), text, lstrlenW(text));

    const int hpBarHeight = 20;
    const RECT barBackground = {
        static_cast<LONG>(x),
        static_cast<LONG>(y - hpBarHeight),
        static_cast<LONG>(x + size),
        static_cast<LONG>(y - hpBarHeight / 2)
    };

    HBRUSH backgroundBrush = CreateSolidBrush(RGB(100, 100, 100));
    FillRect(dc, &barBackground, backgroundBrush);
    DeleteObject(backgroundBrush);

    RECT hpBar = barBackground;
    hpBar.right = static_cast<LONG>(x + hp / 3);

    HBRUSH hpBrush = CreateSolidBrush(RGB(255, 0, 0));
    FillRect(dc, &hpBar, hpBrush);
    DeleteObject(hpBrush);
}


void Render::DrawSprite(HDC dc, CImage& image,
    float x, float y, float width, float height,
    int sourceWidth, int sourceHeight)
{
    if (image.IsNull())
        return;

    image.Draw(dc,
        static_cast<int>(x), static_cast<int>(y),
        static_cast<int>(width), static_cast<int>(height),
        0, 0, sourceWidth, sourceHeight);
}


void Render::DrawMeteorWarning(HDC dc, int x, int endY)
{
    HPEN pen = CreatePen(PS_SOLID, 3, RGB(255, 0, 0));
    if (pen == nullptr)
        return;

    HGDIOBJ previousPen = SelectObject(dc, pen);
    MoveToEx(dc, x, 0, nullptr);
    LineTo(dc, x, endY);
    SelectObject(dc, previousPen);
    DeleteObject(pen);
}


void Render::DrawFog(
    HDC dc, CImage& image, int width, int height, BYTE alpha)
{
    if (image.IsNull() || width <= 0 || height <= 0 || alpha == 0)
        return;

    HDC fogDC = image.GetDC();
    if (fogDC == nullptr)
        return;

    const BLENDFUNCTION blend = {
        AC_SRC_OVER, 0, alpha, AC_SRC_ALPHA
    };

    AlphaBlend(dc, 0, 0, width, height,
        fogDC, 0, 0, image.GetWidth(), image.GetHeight(), blend);

    image.ReleaseDC();
}

void Render::DrawFade(HDC dc, int width, int height, BYTE alpha)
{
    if (width <= 0 || height <= 0 || alpha == 0)
        return;

    HDC fadeDC = CreateCompatibleDC(dc);
    if (fadeDC == nullptr)
        return;

    // 단색 픽셀 하나를 화면 전체로 늘려 그립니다.
    HBITMAP bitmap = CreateCompatibleBitmap(dc, 1, 1);
    if (bitmap == nullptr)
    {
        DeleteDC(fadeDC);
        return;
    }

    HGDIOBJ previous = SelectObject(fadeDC, bitmap);
    if (previous != nullptr)
    {
        SetPixelV(fadeDC, 0, 0, RGB(255, 255, 240));

        const BLENDFUNCTION blend = { AC_SRC_OVER, 0, alpha, 0 };
        AlphaBlend(dc, 0, 0, width, height,
            fadeDC, 0, 0, 1, 1, blend);

        SelectObject(fadeDC, previous);
    }

    DeleteObject(bitmap);
    DeleteDC(fadeDC);
}


void Render::DrawStatusIcon(HDC dc, CImage& image,
    int x, int y, int size, int sourceWidth, int sourceHeight)
{
    const int margin = 5;
    HPEN pen = CreatePen(PS_SOLID, 3, RGB(255, 255, 200));

    if (pen != nullptr)
    {
        HGDIOBJ oldPen = SelectObject(dc, pen);
        HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));

        Rectangle(dc, x - margin, y - margin,
            x + size + margin, y + size + margin);

        SelectObject(dc, oldBrush);
        SelectObject(dc, oldPen);
        DeleteObject(pen);
    }

    DrawSprite(dc, image, x, y, size, size, sourceWidth, sourceHeight);
}

void Render::DrawPause(HDC dc, int width, int height)
{
    LOGFONTW font{};
    HFONT boldFont = nullptr;
    HGDIOBJ oldFont = nullptr;
    if (GetObjectW(GetCurrentObject(dc, OBJ_FONT), sizeof(font), &font) != 0)
    {
        font.lfWeight = FW_BOLD;
        boldFont = CreateFontIndirectW(&font);
        if (boldFont)
            oldFont = SelectObject(dc, boldFont);
    }

    const int centerX = width / 2;
    const int centerY = height / 2;
    RECT box = { centerX - 100, centerY - 50,
                 centerX + 100, centerY + 50 };

    DrawPausePanel(dc, box);

    const COLORREF oldColor = SetTextColor(dc, RGB(0, 0, 0));
    const int oldMode = SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, L"GamePause", -1, &box,
        DT_VCENTER | DT_SINGLELINE | DT_CENTER);
    SetBkMode(dc, oldMode);
    SetTextColor(dc, oldColor);
    if (boldFont)
    {
        SelectObject(dc, oldFont);
        DeleteObject(boldFont);
    }
}



void Render::DrawStartScreen(HDC dc, int width, int height,
    CImage& background, CImage& title, CImage& startButton,
        CImage& emptySlot, CImage& readySlot, const bool (&occupied)[2],
    int myPlayerNumber, int hostPlayerNumber, bool lobbyReady, bool roomFull)
{
    const int centerX = width / 2;
    const int centerY = height / 2;

    if (!background.IsNull())
    {
        DrawSprite(dc, background, 0, 0, width, height,
            background.GetWidth(), background.GetHeight());
    }

    if (!title.IsNull())
    {
        DrawSprite(dc, title, centerX - 150, centerY - 135, 300, 90,
            title.GetWidth(), title.GetHeight());
    }

    if (!roomFull && !startButton.IsNull())
    {
        DrawSprite(dc, startButton, centerX - 150, centerY - 80, 300, 200,
            startButton.GetWidth(), startButton.GetHeight());
    }

    const wchar_t* message = roomFull ? L"Room is full" : myPlayerNumber == 0 ? L"Connecting to server..." :
        (!occupied[0] || !occupied[1] || !lobbyReady) ? L"Waiting for another player" :
        myPlayerNumber == hostPlayerNumber ? L"Click START to begin" : L"Waiting for host to start";
    const int oldMode = SetBkMode(dc, TRANSPARENT);
    const COLORREF oldColor = SetTextColor(dc, RGB(255, 255, 255));

    RECT hint{20, centerY - 110, width - 20, centerY - 86};
    if (roomFull)
    {
        SetTextColor(dc, RGB(0, 0, 0));
        for (int y = -2; y <= 2; ++y)
            for (int x = -2; x <= 2; ++x)
            {
                RECT outline = hint;
                OffsetRect(&outline, x, y);
                DrawTextW(dc, message, -1, &outline,
                    DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            }
        SetTextColor(dc, RGB(255, 255, 255));
    }
    DrawTextW(dc, message, -1, &hint,
        DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    const wchar_t* slotLabels[] = {L"PLAYER 1", L"PLAYER 2"};
    const int slotCenters[] = {centerX - 70, centerX + 70};
    constexpr int slotSize = 64;
    const int slotTop = centerY + 120;

    SetTextColor(dc, RGB(0, 0, 0));
    
    
    for (int i = 0; i < 2; ++i)
    {
        const int slotX = slotCenters[i];

        const bool inLobby = occupied[i] && (lobbyReady || myPlayerNumber == i + 1);
        CImage& image = inLobby ? readySlot : emptySlot;
        if (!image.IsNull())
        {
            DrawSprite(dc, image, slotX - slotSize / 2, slotTop,
                slotSize, slotSize, image.GetWidth(), image.GetHeight());
        }

        RECT label = {slotX - 64, slotTop + slotSize + 4,
            slotX + 64, slotTop + slotSize + 24};
        wchar_t slotText[64]{};
        swprintf_s(slotText, L"%s%s%s", slotLabels[i],
            myPlayerNumber == i + 1 ? L" (YOU)" : L"",
            hostPlayerNumber == i + 1 ? L" HOST" : L"");
        DrawTextW(dc, slotText, -1, &label, DT_CENTER | DT_SINGLELINE);

    }

    SetTextColor(dc, oldColor);
    SetBkMode(dc, oldMode);
}


void Render::DrawResultScreen(HDC dc, int width, int height,
    CImage& background, CImage& resultImage, float playTime, int score, bool returnPending)
{
    const int centerX = width / 2;
    const int centerY = height / 2;

    if (!background.IsNull())
    {
        DrawSprite(dc, background, 0, 0, width, height,
            background.GetWidth(), background.GetHeight());
    }

    if (!resultImage.IsNull())
    {
        DrawSprite(dc, resultImage,
            centerX - 150, centerY - 100, 300, 200,
            resultImage.GetWidth(), resultImage.GetHeight());
    }

    LOGFONTW font{};
    HFONT boldFont = nullptr;
    HGDIOBJ oldFont = nullptr;
    if (GetObjectW(GetCurrentObject(dc, OBJ_FONT), sizeof(font), &font) != 0)
    {
        font.lfWeight = FW_BOLD;
        boldFont = CreateFontIndirectW(&font);
        if (boldFont)
            oldFont = SelectObject(dc, boldFont);
    }

    const int oldMode = SetBkMode(dc, TRANSPARENT);

    const wchar_t* message = returnPending ? L"메인화면으로 이동 중..." : L"r을 눌러 메인화면으로 가기";
    RECT returnLine{20, centerY + 110, width - 20, centerY + 134};
    RECT quitLine{20, centerY + 138, width - 20, centerY + 162};
    DrawTextW(dc, message, -1, &returnLine, DT_CENTER | DT_SINGLELINE | DT_NOPREFIX);
    DrawTextW(dc, L"q를 눌러 종료", -1, &quitLine, DT_CENTER | DT_SINGLELINE | DT_NOPREFIX);

    wchar_t timeText[64];
    swprintf_s(timeText, _countof(timeText),
        L"Your PlayTime: %.1f sec", playTime);
    TextOutW(dc, centerX - 70, centerY + 170, timeText, lstrlenW(timeText));

    wchar_t scoreText[64];
    swprintf_s(scoreText, _countof(scoreText), L"Your Score: %d", score);
    TextOutW(dc, centerX - 60, centerY + 198, scoreText, lstrlenW(scoreText));

    SetBkMode(dc, oldMode);
    if (boldFont)
    {
        SelectObject(dc, oldFont);
        DeleteObject(boldFont);
    }
}

void Render::DrawPauseRequest(HDC dc, int width, int height, const wchar_t* text)
{
    RECT panel{width / 2 - 110, height - 78, width / 2 + 110, height - 16};
    DrawPausePanel(dc, panel);
    LOGFONTW font{};
    HFONT boldFont = nullptr;
    HGDIOBJ oldFont = nullptr;
    if (GetObjectW(GetCurrentObject(dc, OBJ_FONT), sizeof(font), &font) != 0)
    {
        font.lfWeight = FW_BOLD;
        boldFont = CreateFontIndirectW(&font);
        if (boldFont)
            oldFont = SelectObject(dc, boldFont);
    }

    const auto oldColor = SetTextColor(dc, RGB(0, 0, 0));
    const auto oldMode = SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, text, -1, &panel, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SetBkMode(dc, oldMode);
    SetTextColor(dc, oldColor);
    if (boldFont)
    {
        SelectObject(dc, oldFont);
        DeleteObject(boldFont);
    }
}

void Render::DrawSpectator(HDC dc, int width, int height, int remainingSeconds)
{
    constexpr int panelSize = 107;
    constexpr int margin = 12;
    RECT panel{width - margin - panelSize, height - margin - panelSize,
        width - margin, height - margin};
    const COLORREF oldColor = SetTextColor(dc, RGB(0, 0, 0));
    const int oldMode = SetBkMode(dc, TRANSPARENT);
    wchar_t text[80]{};
    swprintf_s(text, _countof(text), L"관전 중\n부활까지 %d초",
        (std::max)(0, remainingSeconds));
    RECT textSize{0, 0, panelSize - margin * 2, 0};
    DrawTextW(dc, text, -1, &textSize, DT_CALCRECT | DT_CENTER | DT_NOPREFIX);
    RECT textRect{panel.left + margin,
        panel.top + (panelSize - (textSize.bottom - textSize.top)) / 2,
        panel.right - margin, panel.bottom - margin};
    DrawTextW(dc, text, -1, &textRect, DT_CENTER | DT_TOP | DT_NOPREFIX);
    SetBkMode(dc, oldMode);
    SetTextColor(dc, oldColor);
}

void Render::DrawScores(HDC dc, int player1Score, int player2Score,
    int player1Hp, int player2Hp)
{
    // 팀 총점 = 플레이어1 점수 + 플레이어2 점수
    const long long teamScore = static_cast<long long>(player1Score) + player2Score;

    const int oldMode = SetBkMode(dc, TRANSPARENT);
    const COLORREF oldColor = SetTextColor(dc, RGB(0, 0, 0));

    wchar_t text[64];

    swprintf_s(text, _countof(text),
        L"PLAYER 1 : %d  HP : %d/%d", player1Score,
        std::clamp(player1Hp, 0, MAX_PLAYER_HP), MAX_PLAYER_HP);
    TextOutW(dc, 20, 20, text, lstrlenW(text));

    swprintf_s(text, _countof(text),
        L"PLAYER 2 : %d  HP : %d/%d", player2Score,
        std::clamp(player2Hp, 0, MAX_PLAYER_HP), MAX_PLAYER_HP);
    TextOutW(dc, 20, 42, text, lstrlenW(text));

    swprintf_s(text, _countof(text),
        L"TEAM : %lld", teamScore);
    TextOutW(dc, 20, 64, text, lstrlenW(text));

    SetTextColor(dc, oldColor);
    SetBkMode(dc, oldMode);

}
