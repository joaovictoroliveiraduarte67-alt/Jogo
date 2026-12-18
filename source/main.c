#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <io/pad.h>
#include <io/kb.h>
#include <io/mouse.h>
#include <sysutil/sysutil.h>
#include <sysutil/video.h>
#include <rsx/rsx.h>
#include <rsx/gcm_sys.h>

#define RENDER_W 320
#define RENDER_H 240
#define MAP_SIZE 21
#define TOTAL_FUSES 5

// 0: Chão | 1: Parede | 2: Parede Manchada | 3: Pilar | 4: Barril | 5: Monstro | 8: Player | 9: Saída
const int MAP_GRID[MAP_SIZE][MAP_SIZE] = {
  {1,1,1,1,1,1,1,1,1,1,9,1,1,1,1,1,1,1,1,1,1},
  {1,0,0,0,1,0,0,0,0,0,5,0,0,0,0,0,1,0,0,0,1},
  {1,0,4,0,1,0,1,1,1,0,0,0,1,1,1,0,1,0,4,0,1},
  {1,0,0,0,0,0,1,0,0,0,3,0,0,0,1,0,0,0,0,0,1},
  {1,1,1,0,1,1,1,0,1,1,1,1,1,0,1,1,1,0,1,1,1},
  {1,0,0,0,0,0,0,0,1,0,0,0,1,0,0,0,0,0,0,0,1},
  {1,0,3,0,1,1,0,1,1,0,4,0,1,1,0,1,1,0,3,0,1},
  {1,0,0,0,1,0,0,0,0,0,0,0,0,0,0,0,1,0,0,0,1},
  {1,1,0,1,1,0,1,0,1,1,0,1,1,0,1,0,1,1,0,1,1},
  {1,0,0,0,0,0,1,0,0,0,0,0,0,0,1,0,0,0,0,0,1},
  {1,0,4,0,1,0,1,0,3,0,0,0,3,0,1,0,1,0,4,0,1},
  {1,0,0,0,1,0,0,0,0,0,0,0,0,0,0,0,1,0,0,0,1},
  {1,1,1,0,1,1,1,0,1,1,0,1,1,0,1,1,1,0,1,1,1},
  {1,0,0,0,0,0,0,0,1,0,0,0,1,0,0,0,0,0,0,0,1},
  {1,0,3,0,1,0,1,1,1,0,4,0,1,1,1,0,1,0,3,0,1},
  {1,0,0,0,1,0,0,0,0,0,0,0,0,0,0,0,1,0,0,0,1},
  {1,1,0,1,1,1,0,1,1,1,0,1,1,1,0,1,1,1,0,1,1},
  {1,0,0,0,0,0,0,1,0,0,0,0,0,1,0,0,0,0,0,0,1},
  {1,0,4,0,1,1,0,1,0,3,0,3,0,1,0,1,1,0,4,0,1},
  {1,0,0,0,1,0,0,0,0,0,8,0,0,0,0,0,1,0,0,0,1},
  {1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1}
};

typedef struct {
    float x, y;
    float dirX, dirY;
    float planeX, planeY;
    float battery;
    int flashlightOn;
    int fuses;
    int exitUnlocked;
} Player;

typedef struct {
    float x, y;
    int active;
} Entity;

static Entity fuses[TOTAL_FUSES] = {
    {1.5f, 1.5f, 1},
    {19.5f, 1.5f, 1},
    {10.5f, 6.5f, 1},
    {1.5f, 10.5f, 1},
    {19.5f, 10.5f, 1}
};

static uint32_t fb_soft[RENDER_W * RENDER_H];
static float zbuffer[RENDER_W];
static int running = 1;
static int game_state = 0; // 0: jogando | 1: game over | 2: vitoria

// RSX / Video
static gcmContextData *context = NULL;
static uint32_t *video_buf[2] = {NULL, NULL};
static uint32_t video_offset[2] = {0, 0};
static int current_fb = 0;
static int disp_w = 1280, disp_h = 720;

void sysutil_callback(uint64_t status, uint64_t param, void *userdata) {
    if (status == SYSUTIL_EXIT_GAME) running = 0;
}

void init_video() {
    void *host_addr = memalign(1024 * 1024, 1024 * 1024);
    context = rsxInit(0x10000, 1024 * 1024, host_addr);

    videoState state;
    videoGetState(0, 0, &state);
    videoResolution res;
    videoGetResolution(state.displayMode.resolution, &res);
    disp_w = res.width;
    disp_h = res.height;

    videoConfiguration vconfig;
    memset(&vconfig, 0, sizeof(vconfig));
    vconfig.resolution = state.displayMode.resolution;
    vconfig.format = VIDEO_BUFFER_FORMAT_XRGB;
    vconfig.pitch = disp_w * 4;
    videoConfigure(0, &vconfig, NULL, 0);

    gcmSetFlipMode(GCM_FLIP_VSYNC);

    for (int i = 0; i < 2; i++) {
        video_buf[i] = rsxMemalign(64, disp_w * disp_h * 4);
        rsxAddressToOffset(video_buf[i], &video_offset[i]);
        gcmSetDisplayBuffer(i, video_offset[i], disp_w * 4, disp_w, disp_h);
    }
}

void flip_video() {
    uint32_t *dst = video_buf[current_fb];
    for (int y = 0; y < disp_h; y++) {
        int sy = (y * RENDER_H) / disp_h;
        uint32_t *src_row = &fb_soft[sy * RENDER_W];
        uint32_t *dst_row = &dst[y * disp_w];
        for (int x = 0; x < disp_w; x++) {
            dst_row[x] = src_row[(x * RENDER_W) / disp_w];
        }
    }

    gcmSetFlip(context, current_fb);
    rsxFlushBuffer(context);
    gcmSetWaitFlip(context);
    current_fb ^= 1;
}

int is_solid(float x, float y, int ignore_exit) {
    int gx = (int)x, gy = (int)y;
    if (gx < 0 || gx >= MAP_SIZE || gy < 0 || gy >= MAP_SIZE) return 1;
    int cell = MAP_GRID[gy][gx];
    if (cell == 9 && !ignore_exit) return 1;
    return (cell == 1 || cell == 2 || cell == 3 || cell == 4);
}

void rotate_player(Player *p, float rot) {
    float oldDirX = p->dirX;
    p->dirX = p->dirX * cosf(rot) - p->dirY * sinf(rot);
    p->dirY = oldDirX * sinf(rot) + p->dirY * cosf(rot);
    float oldPlaneX = p->planeX;
    p->planeX = p->planeX * cosf(rot) - p->planeY * sinf(rot);
    p->planeY = oldPlaneX * sinf(rot) + p->planeY * cosf(rot);
}

void draw_sprite(Player *p, float sx, float sy, uint32_t color, float scale) {
    float spriteX = sx - p->x;
    float spriteY = sy - p->y;

    float invDet = 1.0f / (p->planeX * p->dirY - p->dirX * p->planeY);
    float transformX = invDet * (p->dirY * spriteX - p->dirX * spriteY);
    float transformY = invDet * (-p->planeY * spriteX + p->planeX * spriteY);
    if (transformY <= 0.1f) return;

    int screenX = (int)((RENDER_W / 2) * (1.0f + transformX / transformY));
    int spriteH = abs((int)(RENDER_H / transformY * scale));
    int spriteW = spriteH / 2;

    int drawStartY = -spriteH / 2 + RENDER_H / 2;
    int drawEndY   =  spriteH / 2 + RENDER_H / 2;
    if (drawStartY < 0) drawStartY = 0;
    if (drawEndY >= RENDER_H) drawEndY = RENDER_H - 1;

    int drawStartX = -spriteW / 2 + screenX;
    int drawEndX   =  spriteW / 2 + screenX;
    if (drawStartX < 0) drawStartX = 0;
    if (drawEndX >= RENDER_W) drawEndX = RENDER_W - 1;

    for (int x = drawStartX; x < drawEndX; x++) {
        if (transformY < zbuffer[x]) {
            for (int y = drawStartY; y < drawEndY; y++) {
                fb_soft[y * RENDER_W + x] = color;
            }
        }
    }
}

void render_frame(Player *p, Entity *monster) {
    for (int y = 0; y < RENDER_H; y++) {
        uint32_t col = (y < RENDER_H / 2) ? 0x000F1110 : 0x001A1B19;
        for (int x = 0; x < RENDER_W; x++) fb_soft[y * RENDER_W + x] = col;
    }

    for (int x = 0; x < RENDER_W; x++) {
        float cameraX = 2.0f * x / (float)RENDER_W - 1.0f;
        float rayDirX = p->dirX + p->planeX * cameraX;
        float rayDirY = p->dirY + p->planeY * cameraX;

        int mapX = (int)p->x, mapY = (int)p->y;
        float deltaDistX = (rayDirX == 0) ? 1e30f : fabsf(1.0f / rayDirX);
        float deltaDistY = (rayDirY == 0) ? 1e30f : fabsf(1.0f / rayDirY);
        float sideDistX, sideDistY;
        int stepX, stepY, hit = 0, side = 0;

        if (rayDirX < 0) { stepX = -1; sideDistX = (p->x - mapX) * deltaDistX; }
        else { stepX = 1; sideDistX = (mapX + 1.0f - p->x) * deltaDistX; }
        if (rayDirY < 0) { stepY = -1; sideDistY = (p->y - mapY) * deltaDistY; }
        else { stepY = 1; sideDistY = (mapY + 1.0f - p->y) * deltaDistY; }

        while (!hit) {
            if (sideDistX < sideDistY) { sideDistX += deltaDistX; mapX += stepX; side = 0; }
            else { sideDistY += deltaDistY; mapY += stepY; side = 1; }
            if (mapX < 0 || mapX >= MAP_SIZE || mapY < 0 || mapY >= MAP_SIZE) break;
            int c = MAP_GRID[mapY][mapX];
            if (c == 1 || c == 2 || c == 9) hit = 1;
        }
        if (!hit) { zbuffer[x] = 100.0f; continue; }

        float perpWallDist = (side == 0) ? (sideDistX - deltaDistX) : (sideDistY - deltaDistY);
        if (perpWallDist < 0.1f) perpWallDist = 0.1f;
        zbuffer[x] = perpWallDist;

        int lineHeight = (int)(RENDER_H / perpWallDist);
        int drawStart = -lineHeight / 2 + RENDER_H / 2;
        int drawEnd   =  lineHeight / 2 + RENDER_H / 2;
        if (drawStart < 0) drawStart = 0;
        if (drawEnd >= RENDER_H) drawEnd = RENDER_H - 1;

        float fog = 1.0f / (1.0f + perpWallDist * perpWallDist * (p->flashlightOn ? 0.08f : 0.45f));
        if (side == 1) fog *= 0.7f;

        int cell = MAP_GRID[mapY][mapX];
        int r = 90, g = 94, b = 90;
        if (cell == 2) { r = 140; g = 25; b = 25; }
        if (cell == 9) {
            if (p->exitUnlocked) { r = 30; g = 180; b = 40; }
            else { r = 160; g = 20; b = 20; }
        }

        uint32_t color = ((int)(r * fog) << 16) | ((int)(g * fog) << 8) | (int)(b * fog);
        for (int y = drawStart; y < drawEnd; y++) fb_soft[y * RENDER_W + x] = color;
    }

    for (int i = 0; i < TOTAL_FUSES; i++) {
        if (fuses[i].active) draw_sprite(p, fuses[i].x, fuses[i].y, 0x00E6C845, 0.35f);
    }
    draw_sprite(p, monster->x, monster->y, 0x00AA1111, 0.95f);

    // Efeito CRT (scanlines)
    for (int y = 0; y < RENDER_H; y += 2) {
        for (int x = 0; x < RENDER_W; x++) {
            uint32_t c = fb_soft[y * RENDER_W + x];
            fb_soft[y * RENDER_W + x] = ((c >> 1) & 0x007F7F7F);
        }
    }
}

void reset_game(Player *p, Entity *m) {
    p->x = 10.5f; p->y = 19.5f;
    p->dirX = 0.0f; p->dirY = -1.0f;
    p->planeX = 0.66f; p->planeY = 0.0f;
    p->battery = 100.0f; p->flashlightOn = 1;
    p->fuses = 0; p->exitUnlocked = 0;
    m->x = 10.5f; m->y = 1.5f; m->active = 1;
    for (int i = 0; i < TOTAL_FUSES; i++) fuses[i].active = 1;
    game_state = 0;
}

int main(int argc, const char *argv[]) {
    sysUtilRegisterCallback(SYSUTIL_EVENT_SLOT0, sysutil_callback, NULL);
    init_video();
    ioPadInit(7);
    ioKbInit(1);
    ioMouseInit(1);

    ioKbSetCodeType(0, KB_CODETYPE_RAW);

    Player player;
    Entity monster;
    reset_game(&player, &monster);

    padInfo padinfo;
    padData paddata;
    kbInfo kbinfo;
    kbData kbdata;
    mouseInfo mouseinfo;
    mouseData mousedata;

    int prevLightBtn = 0;

    while (running) {
        sysUtilCheckCallback();

        float moveFwd = 0.0f;
        float moveStrafe = 0.0f;
        int isRunning = 0;
        int toggleLight = 0;
        int actionRestart = 0;

        // 1. DualShock 3
        ioPadGetInfo(&padinfo);
        if (padinfo.status[0]) {
            ioPadGetData(0, &paddata);
            if (paddata.BTN_START) break;
            if (paddata.BTN_CROSS) actionRestart = 1;
            if (paddata.BTN_R2) isRunning = 1;
            if (paddata.BTN_SQUARE) toggleLight = 1;

            float lx = (paddata.ANA_L_H - 128) / 128.0f;
            float ly = (paddata.ANA_L_V - 128) / 128.0f;
            if (fabsf(lx) > 0.15f) moveStrafe += lx;
            if (fabsf(ly) > 0.15f) moveFwd += -ly;

            float rx = (paddata.ANA_R_H - 128) / 128.0f;
            if (fabsf(rx) > 0.15f) rotate_player(&player, -rx * 0.048f);
        }

        // 2. Teclado USB
        ioKbGetInfo(&kbinfo);
        if (kbinfo.status[0]) {
            ioKbRead(0, &kbdata);
            if (kbdata.mkey & (KB_MKEY_L_SHIFT | KB_MKEY_R_SHIFT)) isRunning = 1;

            for (int i = 0; i < kbdata.nb_keycode; i++) {
                uint16_t k = kbdata.keycode[i];
                if (k == 0x1A) moveFwd += 1.0f;    // W
                if (k == 0x16) moveFwd -= 1.0f;    // S
                if (k == 0x04) moveStrafe -= 1.0f; // A
                if (k == 0x07) moveStrafe += 1.0f; // D
                if (k == 0x09) toggleLight = 1;    // F
                if (k == 0x08 || k == 0x28) actionRestart = 1; // E ou Enter
                if (k == 0x29) running = 0;        // ESC
            }
        }

        // 3. Mouse USB
        ioMouseGetInfo(&mouseinfo);
        if (mouseinfo.status[0]) {
            ioMouseGetData(0, &mousedata);
            if (mousedata.x_axis != 0) {
                rotate_player(&player, -mousedata.x_axis * 0.0045f);
            }
            if (mousedata.buttons & MOUSE_BUTTON_LEFT) actionRestart = 1;
            if (mousedata.buttons & MOUSE_BUTTON_RIGHT) toggleLight = 1;
        }

        if (game_state != 0) {
            if (actionRestart) reset_game(&player, &monster);
        } else {
            float speed = isRunning ? 0.095f : 0.055f;
            if (moveFwd != 0.0f || moveStrafe != 0.0f) {
                float len = hypotf(moveFwd, moveStrafe);
                if (len > 1.0f) { moveFwd /= len; moveStrafe /= len; }
                float nx = player.x + (player.dirX * moveFwd + player.planeX * moveStrafe) * speed;
                float ny = player.y + (player.dirY * moveFwd + player.planeY * moveStrafe) * speed;
                if (!is_solid(nx, player.y, player.exitUnlocked)) player.x = nx;
                if (!is_solid(player.x, ny, player.exitUnlocked)) player.y = ny;
            }

            if (toggleLight && !prevLightBtn && player.battery > 0) {
                player.flashlightOn = !player.flashlightOn;
            }
            prevLightBtn = toggleLight;

            if (player.flashlightOn && player.battery > 0) {
                player.battery -= 0.012f;
                if (player.battery <= 0) { player.battery = 0; player.flashlightOn = 0; }
            }

            for (int i = 0; i < TOTAL_FUSES; i++) {
                if (fuses[i].active) {
                    float d = hypotf(player.x - fuses[i].x, player.y - fuses[i].y);
                    if (d < 0.85f) {
                        fuses[i].active = 0;
                        player.fuses++;
                        if (player.fuses >= TOTAL_FUSES) player.exitUnlocked = 1;
                    }
                }
            }

            float mx = player.x - monster.x;
            float my = player.y - monster.y;
            float dist = hypotf(mx, my);
            if (dist > 0.1f) {
                float mspeed = 0.022f + player.fuses * 0.004f;
                float nmx = monster.x + (mx / dist) * mspeed;
                float nmy = monster.y + (my / dist) * mspeed;
                if (!is_solid(nmx, monster.y, 1)) monster.x = nmx;
                if (!is_solid(monster.x, nmy, 1)) monster.y = nmy;
            }
            if (dist < 0.65f) game_state = 1;
            if (player.exitUnlocked && player.y < 1.2f) game_state = 2;
        }

        render_frame(&player, &monster);

        if (game_state != 0) {
            uint32_t col = (game_state == 1) ? 0x00660000 : 0x00116611;
            for (int i = 0; i < RENDER_W * RENDER_H; i++) fb_soft[i] = col;
        }

        flip_video();
    }

    ioMouseEnd();
    ioKbEnd();
    ioPadEnd();
    return 0;
}
