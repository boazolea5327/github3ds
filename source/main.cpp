/* * Copyright (C) 2026 Morris,Artendo * * This program is free software: you can redistribute it and/or modify * it under the terms of the GNU General Public License as published by * the Free Software Foundation, either version 3 of the License, or * (at your option) any later version. */
#include <3ds.h>
#include <citro2d.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <curl/curl.h>
#include <string.h>

#define ACCENT C2D_Color32(60, 120, 200, 255)

int currentTheme = 0;

u32 T_BG, T_HEADER, T_SIDEBAR, T_LINE, T_SELECT,
    T_SCROLL_BG, T_SCROLL_FG, T_BTN, T_BTN_BORDER,
    T_TEXT, T_TEXT_DIM;

void applyTheme() {
    if (currentTheme == 0) { 
        T_BG         = C2D_Color32(30,  30,  30,  255);
        T_HEADER     = C2D_Color32(20,  20,  20,  255);
        T_SIDEBAR    = C2D_Color32(22,  22,  22,  255);
        T_LINE       = C2D_Color32(90,  90,  90,  255);
        T_SELECT     = C2D_Color32(75,  75,  75,  255);
        T_SCROLL_BG  = C2D_Color32(60,  60,  60,  255);
        T_SCROLL_FG  = C2D_Color32(180, 180, 180, 255);
        T_BTN        = C2D_Color32(50,  50,  50,  255);
        T_BTN_BORDER = C2D_Color32(100, 100, 100, 255);
        T_TEXT       = C2D_Color32(255, 255, 255, 255);
        T_TEXT_DIM   = C2D_Color32(180, 180, 180, 255);
    } else { // Light
        T_BG         = C2D_Color32(240, 240, 240, 255);
        T_HEADER     = C2D_Color32(210, 210, 210, 255);
        T_SIDEBAR    = C2D_Color32(220, 220, 220, 255);
        T_LINE       = C2D_Color32(160, 160, 160, 255);
        T_SELECT     = C2D_Color32(180, 200, 230, 255);
        T_SCROLL_BG  = C2D_Color32(190, 190, 190, 255);
        T_SCROLL_FG  = C2D_Color32(80,  80,  80,  255);
        T_BTN        = C2D_Color32(200, 200, 200, 255);
        T_BTN_BORDER = C2D_Color32(140, 140, 140, 255);
        T_TEXT       = C2D_Color32(10,  10,  10,  255);
        T_TEXT_DIM   = C2D_Color32(80,  80,  80,  255);
    }
}

#define SETTINGS_FILE "sdmc:/GitHub/settings.bin"

void saveSettings() {
    FILE *f = fopen(SETTINGS_FILE, "wb");
    if (f) { fwrite(&currentTheme, sizeof(int), 1, f); fclose(f); }
}

void loadSettings() {
    FILE *f = fopen(SETTINGS_FILE, "rb");
    if (f) { fread(&currentTheme, sizeof(int), 1, f); fclose(f); }
}

#define FAV_FILE        "sdmc:/GitHub/favorites.txt"
#define MAX_FAVS        50
#define GITLAB_JSON_URL "https://gitlab.com/gitbrew/GitHub3DS/-/raw/files/files/apps.json"

// Categories for left sidebar(●'◡'●)
#define CAT_SEARCH   0
#define CAT_USER     1
#define CAT_FAVS     2
#define CAT_RECS     3
#define CAT_SETTINGS 4
#define CAT_CREDITS  5
#define CAT_COUNT    6

#define SIDEBAR_W    90

typedef struct {
    char name[128];
    char downloadUrl[256];
    bool isNewRelease;
} ListEntry;

ListEntry listItems[150];
int itemCount = 0, selectedIndex = 0, scrollOffset = 0;

int viewMode = 0;
int selectedCat = CAT_SEARCH;

char currentRepoName[128] = "", selectedFileName[128] = "";
bool isBusy = false;
double progress_percent = 0.0;
int dotCount = 0;
u32 lastTick = 0;
char *api_buffer = NULL;
size_t api_buffer_size = 0;
char favorites[MAX_FAVS][128];
int favCount = 0;
C2D_TextBuf staticBuf;

char threadDlUrl[256];
char threadDlPath[256];

void drawText(C2D_TextBuf buf, const char* str, float x, float y, float size, u32 color) {
    C2D_Text text;
    C2D_TextParse(&text, buf, str);
    C2D_TextOptimize(&text);
    C2D_DrawText(&text, C2D_WithColor, x, y, 0.95f, size, size, color);
}
void drawMainText(C2D_TextBuf buf, const char* str, float x, float y, float size) {
    drawText(buf, str, x, y, size, T_TEXT);
}
void drawDimText(C2D_TextBuf buf, const char* str, float x, float y, float size) {
    drawText(buf, str, x, y, size, T_TEXT_DIM);
}

// Favourites❤️
void loadFavorites() {
    favCount = 0;
    FILE *f = fopen(FAV_FILE, "r");
    if (!f) return;
    while (favCount < MAX_FAVS && fgets(favorites[favCount], 128, f)) {
        char *nl = strchr(favorites[favCount], '\n');
        if (nl) *nl = '\0';
        if (strlen(favorites[favCount]) > 0) favCount++;
    }
    fclose(f);
}
void saveFavorites() {
    mkdir("sdmc:/GitHub", 0777);
    FILE *f = fopen(FAV_FILE, "w");
    if (!f) return;
    for (int i = 0; i < favCount; i++) fprintf(f, "%s\n", favorites[i]);
    fclose(f);
}
bool isFavorite(const char *name) {
    for (int i = 0; i < favCount; i++)
        if (strcmp(favorites[i], name) == 0) return true;
    return false;
}
void toggleFavorite(const char *name) {
    for (int i = 0; i < favCount; i++) {
        if (strcmp(favorites[i], name) == 0) {
            for (int j = i; j < favCount - 1; j++) strcpy(favorites[j], favorites[j + 1]);
            favCount--; saveFavorites(); return;
        }
    }
    if (favCount < MAX_FAVS) {
        strncpy(favorites[favCount], name, 127);
        favorites[favCount][127] = '\0';
        favCount++; saveFavorites();
    }
}
void loadFavoritesIntoList() {
    itemCount = 0;
    for (int i = 0; i < favCount && i < 150; i++) {
        strncpy(listItems[i].name, favorites[i], 127);
        listItems[i].downloadUrl[0] = '\0';
        listItems[i].isNewRelease = false;
        itemCount++;
    }
}

//Install ctr-image-archive files ⬇️ (cia files)
void installCIA(const char* path) {
    Handle ciaHandle;
    FILE* f = fopen(path, "rb");
    if (!f) return;
    fseek(f, 0, SEEK_END);
    u64 fileSize = ftell(f);
    fseek(f, 0, SEEK_SET);
    amInit();
    if (R_SUCCEEDED(AM_StartCiaInstall(MEDIATYPE_SD, &ciaHandle))) {
        u32 bufSize = 0x10000;
        u8* buffer = (u8*)malloc(bufSize);
        u64 totalWritten = 0;
        while (totalWritten < fileSize) {
            size_t toRead = (fileSize - totalWritten > bufSize) ? bufSize : (fileSize - totalWritten);
            size_t bytesRead = fread(buffer, 1, toRead, f);
            if (R_FAILED(FSFILE_Write(ciaHandle, NULL, totalWritten, buffer, bytesRead, FS_WRITE_FLUSH))) break;
            totalWritten += bytesRead;
        }
        if (R_SUCCEEDED(AM_FinishCiaInstall(ciaHandle))) {
            fclose(f); free(buffer); remove(path);
        } else { fclose(f); free(buffer); }
    } else { fclose(f); }
    amExit();
}

size_t write_to_ram(void *ptr, size_t size, size_t nmemb, void *userdata) {
    size_t total = size * nmemb;
    char *new_ptr = (char*)realloc(api_buffer, api_buffer_size + total + 1);
    if (!new_ptr) return 0;
    api_buffer = new_ptr;
    memcpy(api_buffer + api_buffer_size, ptr, total);
    api_buffer_size += total;
    api_buffer[api_buffer_size] = '\0';
    return total;
}
int xfer_callback(void *p, curl_off_t dltotal, curl_off_t dlnow, curl_off_t ultotal, curl_off_t ulnow) {
    if (dltotal > 0) progress_percent = ((double)dlnow / (double)dltotal) * 100.0;
    return 0;
}
void performApiRequest(const char* url) {
    isBusy = true;
    CURL *curl = curl_easy_init();
    if (api_buffer) { free(api_buffer); api_buffer = NULL; }
    api_buffer_size = 0;
    if (curl) {
        curl_easy_setopt(curl, CURLOPT_URL, url);
        curl_easy_setopt(curl, CURLOPT_USERAGENT, "GitHub3DS");
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_to_ram);
        curl_easy_perform(curl);
        curl_easy_cleanup(curl);
    }
    isBusy = false;
}

void downloadThread(void *arg) {
    FILE *fp = fopen(threadDlPath, "wb");
    CURL *curl = curl_easy_init();
    if (curl && fp) {
        curl_easy_setopt(curl, CURLOPT_URL, threadDlUrl);
        curl_easy_setopt(curl, CURLOPT_USERAGENT, "GitHub3DS");
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, xfer_callback);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, (size_t(*)(void*,size_t,size_t,void*))fwrite);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, fp);
        curl_easy_perform(curl);
        curl_easy_cleanup(curl);
    }
    if (fp) fclose(fp);
    if (strstr(threadDlPath, ".cia")) installCIA(threadDlPath);
    isBusy = false;
    viewMode = 2;
}

void parseRepos() {
    itemCount = 0; char *p = api_buffer; if (!p) return;
    while (p && (p = strstr(p, "\"full_name\":\"")) && itemCount < 100) {
        p += 13; char *end = strchr(p, '\"');
        if (end) {
            size_t len = end - p; if (len > 127) len = 127;
            strncpy(listItems[itemCount].name, p, len);
            listItems[itemCount].name[len] = '\0';
            listItems[itemCount].isNewRelease = false;
            itemCount++; p = end;
        }
    }
}
void parseGitLabJson() {
    itemCount = 0; char *p = api_buffer; if (!p) return;
    while (p && (p = strstr(p, "\"")) && itemCount < 150) {
        p++; char *end = strchr(p, '\"');
        if (end) {
            size_t len = end - p;
            if (strchr(p, '/') && len < 127) {
                strncpy(listItems[itemCount].name, p, len);
                listItems[itemCount].name[len] = '\0';
                listItems[itemCount].downloadUrl[0] = '\0';
                listItems[itemCount].isNewRelease = false;
                itemCount++;
            }
            p = end + 1;
        } else break;
    }
}
void parseReleases() {
    itemCount = 0; char *p = api_buffer; if (!p) return;
    char *releaseBlock = strstr(p, "\"assets\":[");
    while (releaseBlock && itemCount < 150) {
        bool firstInRel = true;
        char *assetSearch = strstr(releaseBlock, "\"browser_download_url\":\"");
        char *nextRel = strstr(releaseBlock + 10, "\"assets\":[");
        while (assetSearch && (!nextRel || assetSearch < nextRel) && itemCount < 150) {
            char *uStart = assetSearch + 24;
            char *uEnd = strchr(uStart, '\"');
            if (uEnd) {
                size_t uLen = uEnd - uStart;
                strncpy(listItems[itemCount].downloadUrl, uStart, uLen);
                listItems[itemCount].downloadUrl[uLen] = '\0';
                char *nStart = strrchr(listItems[itemCount].downloadUrl, '/') + 1;
                strncpy(listItems[itemCount].name, nStart, 127);
                listItems[itemCount].isNewRelease = firstInRel;
                firstInRel = false; itemCount++;
            }
            assetSearch = strstr(uEnd, "\"browser_download_url\":\"");
        }
        releaseBlock = nextRel;
    }
}

void drawScrollbar(int total, int visible, int offset) {
    if (total <= visible) return;
    float trackH = visible * 25.0f;
    float trackY = 56.0f;
    float barH = (trackH * visible) / total;
    float barY = trackY + (trackH * offset) / total;
    C2D_DrawRectSolid(394, trackY, 0.4f, 5, trackH, T_SCROLL_BG);
    C2D_DrawRectSolid(394, barY,   0.5f, 5, barH,   T_SCROLL_FG);
}

void drawButton(C2D_TextBuf buf, const char* label, float x, float y, float w, float h) {
    C2D_DrawRectSolid(x,     y,     0.2f, w, h, T_BTN_BORDER);
    C2D_DrawRectSolid(x + 1, y + 1, 0.3f, w - 2, h - 2, T_BTN);
    drawMainText(buf, label, x + 5, y + (h - 10) / 2, 0.42f);
}

void drawThemeButton(C2D_TextBuf buf, const char* label, float x, float y, float w, float h, bool active) {
    u32 border = active ? ACCENT : T_BTN_BORDER;
    C2D_DrawRectSolid(x,     y,     0.2f, w, h, border);
    C2D_DrawRectSolid(x + 1, y + 1, 0.3f, w - 2, h - 2, T_BTN);
    drawMainText(buf, label, x + 5, y + (h - 10) / 2, 0.42f);
    if (active) drawDimText(buf, "<", x + w - 14, y + (h - 10) / 2, 0.42f);
}

void drawSidebar(C2D_TextBuf buf, int activeCat) {
    const char* cats[CAT_COUNT] = { "Search", "User", "Favs", "Recs", "Settings", "Credits" };
    C2D_DrawRectSolid(0, 0, 0.1f, SIDEBAR_W, 240, T_SIDEBAR);
    C2D_DrawRectSolid(SIDEBAR_W, 0, 0.15f, 2, 240, T_LINE);
    for (int i = 0; i < CAT_COUNT; i++) {
        float y = i * 38 + 4;
        if (activeCat == i) {
            C2D_DrawRectSolid(2, y, 0.3f, SIDEBAR_W - 4, 34, ACCENT);
            C2D_DrawRectSolid(0, y, 0.4f, 3, 34, T_TEXT);
        }
        drawMainText(buf, cats[i], 10, y + 10, 0.48f);
    }
}

void drawActionPanel(C2D_TextBuf buf, int cat, int vm) {
    float bx = (float)SIDEBAR_W + 8;
    float bw = 320.0f - SIDEBAR_W - 16;

    if (vm == 1) {
        drawDimText(buf, currentRepoName, bx, 4, 0.42f);
        drawButton(buf, "[UP/DOWN] Navigate", bx, 28,  bw, 26);
        drawButton(buf, "[X] Download",       bx, 58,  bw, 26);
        drawButton(buf, "[L] Star Repo",      bx, 88,  bw, 26);
        drawButton(buf, "[B] Back",           bx, 118, bw, 26);
    } else if (vm == 2) {
        drawMainText(buf, "Done!", bx, 80, 0.65f);
        drawButton(buf, "[A / B] Back", bx, 114, bw, 26);
    } else if (vm == 3) {
        drawDimText(buf, "Touch sidebar\nto navigate.", bx, 40, 0.48f);
        drawButton(buf, "[B] Back", bx, 114, bw, 26);
    } else if (vm == 4) {
        // Settings⚙️(just for themes, bruh)
        drawMainText(buf, "Theme", bx, 4, 0.5f);
        drawThemeButton(buf, "Dark  (Standard)", bx, 26, bw, 28, currentTheme == 0);
        drawThemeButton(buf, "Light (White)",    bx, 58, bw, 28, currentTheme == 1);
        drawDimText(buf, "Touch to select", bx, 94, 0.42f);
    } else {
        if (cat == CAT_SEARCH) {
            drawDimText(buf, "Search GitHub repos", bx, 4, 0.44f);
            drawButton(buf, "[Y] Search Repos",    bx, 28,  bw, 26);
            drawButton(buf, "[A] Open Releases",   bx, 58,  bw, 26);
            drawButton(buf, "[L] Star / Unstar",   bx, 88,  bw, 26);
            drawButton(buf, "[UP/DOWN] Navigate",  bx, 118, bw, 26);
        } else if (cat == CAT_USER) {
            drawDimText(buf, "Browse user repos", bx, 4, 0.44f);
            drawButton(buf, "[Y] Enter Username",  bx, 28,  bw, 26);
            drawButton(buf, "[A] Open Releases",   bx, 58,  bw, 26);
            drawButton(buf, "[L] Star / Unstar",   bx, 88,  bw, 26);
            drawButton(buf, "[UP/DOWN] Navigate",  bx, 118, bw, 26);
        } else if (cat == CAT_FAVS) {
            drawDimText(buf, "Your starred repos", bx, 4, 0.44f);
            drawButton(buf, "[A] Open Releases",  bx, 28,  bw, 26);
            drawButton(buf, "[L] Remove Star",    bx, 58,  bw, 26);
            drawButton(buf, "[UP/DOWN] Navigate", bx, 88,  bw, 26);
        } else if (cat == CAT_RECS) {
            drawDimText(buf, "Recommended apps", bx, 4, 0.44f);
            drawButton(buf, "[A] Open Releases",  bx, 28,  bw, 26);
            drawButton(buf, "[UP/DOWN] Navigate", bx, 58,  bw, 26);
        } else if (cat == CAT_CREDITS) {
            drawDimText(buf, "See top screen", bx, 80, 0.48f);
        }
    }
    drawButton(buf, "[START] Quit", bx, 200, bw, 26);
}

bool touchInRect(touchPosition tp, float x, float y, float w, float h) {
    return (tp.px >= (int)x && tp.px <= (int)(x + w) && tp.py >= (int)y && tp.py <= (int)(y + h));
}
int touchedSidebarCat(touchPosition tp) {
    if (tp.px > SIDEBAR_W) return -1;
    for (int i = 0; i < CAT_COUNT; i++) {
        float y = i * 38 + 4;
        if (tp.py >= (int)y && tp.py <= (int)(y + 34)) return i;
    }
    return -1;
}

bool openKeyboard(char* out, size_t maxLen, const char* hint) {
    SwkbdState swkbd;
    swkbdInit(&swkbd, SWKBD_TYPE_NORMAL, 2, -1);
    if (hint) swkbdSetHintText(&swkbd, hint);
    return swkbdInputText(&swkbd, out, maxLen) == SWKBD_BUTTON_CONFIRM;
}

void drawCreditsScreen(C2D_TextBuf buf) {
    drawMainText(buf, "GitHub3DS", 20, 55, 0.9f);
    drawDimText(buf, "by Morris & Artendo", 20, 95, 0.55f);
    drawDimText(buf, "GPL v3 - 2026", 20, 120, 0.5f);
    drawDimText(buf, "Uses: libcurl, citro2d", 20, 150, 0.48f);
    drawDimText(buf, "gitlab.com/MorrisTheGamer", 20, 170, 0.44f);
}

int main(int argc, char* argv[]) {
    gfxInitDefault();
    u32* soc_buffer = (u32*)memalign(0x1000, 0x100000);
    if (soc_buffer) socInit(soc_buffer, 0x100000);
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    C2D_Prepare();
    C3D_RenderTarget* top    = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    C3D_RenderTarget* bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    staticBuf = C2D_TextBufNew(4096);
    loadSettings();
    applyTheme();
    loadFavorites();

    while (aptMainLoop()) {
        hidScanInput();
        u32 kDown = hidKeysDown();
        touchPosition touch;
        hidTouchRead(&touch);

        if (kDown & KEY_START) break;
        lastTick++;
        if (lastTick % 25 == 0) dotCount = (dotCount + 1) % 4;

        if ((kDown & KEY_TOUCH) && !isBusy) {
            int cat = touchedSidebarCat(touch);
            if (cat >= 0) {
                selectedCat = cat;
                selectedIndex = 0;
                scrollOffset  = 0;
                if      (cat == CAT_FAVS)     { loadFavoritesIntoList(); viewMode = 0; }
                else if (cat == CAT_RECS)     { performApiRequest(GITLAB_JSON_URL); parseGitLabJson(); viewMode = 0; }
                else if (cat == CAT_CREDITS)  { viewMode = 3; }
                else if (cat == CAT_SETTINGS) { viewMode = 4; }
                else                          { viewMode = 0; itemCount = 0; }
            }
            if (viewMode == 4) {
                float bx = (float)SIDEBAR_W + 8;
                float bw = 320.0f - SIDEBAR_W - 16;
                if (touchInRect(touch, bx, 26, bw, 28)) { currentTheme = 0; applyTheme(); saveSettings(); }
                if (touchInRect(touch, bx, 58, bw, 28)) { currentTheme = 1; applyTheme(); saveSettings(); }
            }
        }

        switch (viewMode) {
            case 0: 
            case 4: 
                if (kDown & KEY_Y) {
                    static char sTerm[256] = "";
                    char url[512];
                    if (selectedCat == CAT_USER) {
                        if (openKeyboard(sTerm, 256, "GitHub Username")) {
                            snprintf(url, 512,
                                "https://api.github.com/users/%s/repos?per_page=100&sort=updated",
                                sTerm);
                            performApiRequest(url); parseRepos();
                            selectedIndex = 0; scrollOffset = 0;
                        }
                    } else {
                        if (openKeyboard(sTerm, 256, "Search repos...")) {
                            snprintf(url, 512,
                                "https://api.github.com/search/repositories?q=%s+fork:true&per_page=100",
                                sTerm);
                            performApiRequest(url); parseRepos();
                            selectedIndex = 0; scrollOffset = 0;
                        }
                    }
                }
                if (kDown & KEY_DOWN && selectedIndex < itemCount - 1) { selectedIndex++; if (selectedIndex - scrollOffset > 7) scrollOffset++; }
                if (kDown & KEY_UP   && selectedIndex > 0)             { selectedIndex--; if (selectedIndex < scrollOffset)          scrollOffset--; }
                if (kDown & KEY_A && itemCount > 0) {
                    strncpy(currentRepoName, listItems[selectedIndex].name, 127);
                    char url[512];
                    snprintf(url, 512, "https://api.github.com/repos/%s/releases", currentRepoName);
                    performApiRequest(url); parseReleases();
                    viewMode = 1; selectedIndex = 0; scrollOffset = 0;
                }
                if (kDown & KEY_L && itemCount > 0 && selectedCat != CAT_RECS)
                    toggleFavorite(listItems[selectedIndex].name);
                if (kDown & KEY_B && (selectedCat == CAT_FAVS || selectedCat == CAT_RECS)) {
                    viewMode = 0; itemCount = 0; selectedIndex = 0; scrollOffset = 0;
                    selectedCat = CAT_SEARCH;
                }
                break;

            case 1: // Releases
                if (kDown & KEY_DOWN && selectedIndex < itemCount - 1) { selectedIndex++; if (selectedIndex - scrollOffset > 7) scrollOffset++; }
                if (kDown & KEY_UP   && selectedIndex > 0)             { selectedIndex--; if (selectedIndex < scrollOffset)          scrollOffset--; }
                if (kDown & KEY_B)  { viewMode = 0; }
                if (kDown & KEY_L)  { toggleFavorite(currentRepoName); }
                if (kDown & KEY_X && itemCount > 0) {
                    isBusy = true; progress_percent = 0.0;
                    strncpy(threadDlUrl, listItems[selectedIndex].downloadUrl, 255);
                    if (strstr(listItems[selectedIndex].name, ".3dsx")) {
                        mkdir("sdmc:/3ds", 0777);
                        snprintf(threadDlPath, 256, "sdmc:/3ds/%s", listItems[selectedIndex].name);
                    } else {
                        mkdir("sdmc:/GitHub", 0777);
                        snprintf(threadDlPath, 256, "sdmc:/GitHub/%s", listItems[selectedIndex].name);
                    }
                    threadCreate(downloadThread, NULL, 64*1024, 0x3F, -1, true);
                }
                break;

            case 2: 
                if (kDown & (KEY_A | KEY_B)) { viewMode = 0; itemCount = 0; selectedCat = CAT_SEARCH; }
                break;

            case 3:
                if (kDown & KEY_B) { viewMode = 0; selectedCat = CAT_SEARCH; }
                break;
        }

        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);

        C2D_TargetClear(top, T_BG);
        C2D_SceneBegin(top);

        C2D_DrawRectSolid(0, 0,  0.1f, 400, 40, T_HEADER);
        C2D_DrawRectSolid(0, 38, 0.2f, 400, 2,  T_LINE);

        if (isBusy) {
            char dots[5] = "";
            for (int i = 0; i < dotCount; i++) strcat(dots, ".");
            char pMsg[128];
            snprintf(pMsg, 128, "Loading%s  %d%%", dots, (int)progress_percent);
            C2D_DrawRectSolid(20, 130, 0.1f, 360, 14, T_SCROLL_BG);
            C2D_DrawRectSolid(20, 130, 0.2f, (360.0f * (float)progress_percent) / 100.0f, 14, T_SCROLL_FG);
            drawMainText(staticBuf, pMsg, 20, 105, 0.75f);
        } else if (viewMode == 2) {
            drawMainText(staticBuf, "Download complete!", 20, 80, 0.7f);
            drawDimText(staticBuf, "Press A or B to go back.", 20, 115, 0.55f);
        } else if (viewMode == 3) {
            drawCreditsScreen(staticBuf);
        } else if (viewMode == 4) {
            drawMainText(staticBuf, "Settings", 12, 6, 1.0f);
            drawDimText(staticBuf, "Touch theme buttons on the bottom screen.", 16, 60, 0.48f);
            drawDimText(staticBuf, currentTheme == 0 ? "Active: Dark" : "Active: Light", 16, 85, 0.5f);
        } else {
            drawMainText(staticBuf, "GitHub3DS", 12, 6, 1.0f);
            const char* sub = "";
            if      (viewMode == 0 && selectedCat == CAT_SEARCH) sub = "Search Repositories";
            else if (viewMode == 0 && selectedCat == CAT_USER)   sub = "User Repositories";
            else if (viewMode == 0 && selectedCat == CAT_FAVS)   sub = "Favorites";
            else if (viewMode == 0 && selectedCat == CAT_RECS)   sub = "Recommended";
            else if (viewMode == 1)                               sub = currentRepoName;
            drawDimText(staticBuf, sub, 12, 46, 0.5f);

            if (itemCount == 0 && viewMode == 0) {
                drawDimText(staticBuf, "Touch a category on the bottom screen.", 16, 100, 0.48f);
                drawDimText(staticBuf, "Then press [Y] to search.", 16, 120, 0.48f);
            }

            for (int i = scrollOffset; i < itemCount && i < scrollOffset + 8; i++) {
                float y = 56 + ((i - scrollOffset) * 25);
                if (selectedIndex == i) {
                    C2D_DrawRectSolid(0, y - 2, 0.1f, 390, 24, T_SELECT);
                    drawMainText(staticBuf, ">", 4, y + 1, 0.45f);
                }
                if (isFavorite(listItems[i].name))
                    drawDimText(staticBuf, "*", 382, y + 2, 0.5f);
                drawMainText(staticBuf, listItems[i].name, 16, y + 1, 0.45f);
            }
            drawScrollbar(itemCount, 8, scrollOffset);
        }

        C2D_TargetClear(bottom, T_BG);
        C2D_SceneBegin(bottom);

        drawSidebar(staticBuf, selectedCat);
        drawActionPanel(staticBuf, selectedCat, viewMode);

        C3D_FrameEnd(0);
        C2D_TextBufClear(staticBuf);
    }

    socExit();
    if (soc_buffer) free(soc_buffer);
    gfxExit();
    return 0;
}