#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define MAX_KEYS 512
#define MAX_VARIANTS 8
#define MAX_VOICES 16

typedef struct {
    double start_ms;
    double end_ms;
} TimingRange;

typedef struct {
    int count;
    TimingRange ranges[MAX_VARIANTS];
} KeyDef;

int name_to_evdev(const char* name) {
    if (strncmp(name, "Key", 3) == 0 && strlen(name) == 4) {
        switch (*(name + 3)) {
            case 'Q': return KEY_Q; case 'W': return KEY_W; case 'E': return KEY_E;
            case 'R': return KEY_R; case 'T': return KEY_T; case 'Y': return KEY_Y;
            case 'U': return KEY_U; case 'I': return KEY_I; case 'O': return KEY_O;
            case 'P': return KEY_P; case 'A': return KEY_A; case 'S': return KEY_S;
            case 'D': return KEY_D; case 'F': return KEY_F; case 'G': return KEY_G;
            case 'H': return KEY_H; case 'J': return KEY_J; case 'K': return KEY_K;
            case 'L': return KEY_L; case 'Z': return KEY_Z; case 'X': return KEY_X;
            case 'C': return KEY_C; case 'V': return KEY_V; case 'B': return KEY_B;
            case 'N': return KEY_N; case 'M': return KEY_M;
        }
    }
    if (strncmp(name, "Digit", 5) == 0 && strlen(name) == 6) {
        switch (*(name + 5)) {
            case '1': return KEY_1; case '2': return KEY_2; case '3': return KEY_3;
            case '4': return KEY_4; case '5': return KEY_5; case '6': return KEY_6;
            case '7': return KEY_7; case '8': return KEY_8; case '9': return KEY_9;
            case '0': return KEY_0;
        }
    }
    if (strcmp(name, "Space") == 0)        return KEY_SPACE;
    if (strcmp(name, "Enter") == 0)        return KEY_ENTER;
    if (strcmp(name, "Backspace") == 0)    return KEY_BACKSPACE;
    if (strcmp(name, "Tab") == 0)          return KEY_TAB;
    if (strcmp(name, "Escape") == 0)       return KEY_ESC;
    if (strcmp(name, "ShiftLeft") == 0)    return KEY_LEFTSHIFT;
    if (strcmp(name, "ShiftRight") == 0)   return KEY_RIGHTSHIFT;
    if (strcmp(name, "ControlLeft") == 0)  return KEY_LEFTCTRL;
    if (strcmp(name, "ControlRight") == 0) return KEY_RIGHTCTRL;
    if (strcmp(name, "AltLeft") == 0)      return KEY_LEFTALT;
    if (strcmp(name, "AltRight") == 0)     return KEY_RIGHTALT;
    if (strcmp(name, "CapsLock") == 0)     return KEY_CAPSLOCK;
    if (strcmp(name, "Minus") == 0)        return KEY_MINUS;
    if (strcmp(name, "Equal") == 0)        return KEY_EQUAL;
    if (strcmp(name, "BracketLeft") == 0)  return KEY_LEFTBRACE;
    if (strcmp(name, "BracketRight") == 0) return KEY_RIGHTBRACE;
    if (strcmp(name, "Backslash") == 0)    return KEY_BACKSLASH;
    if (strcmp(name, "Semicolon") == 0)    return KEY_SEMICOLON;
    if (strcmp(name, "Quote") == 0)        return KEY_APOSTROPHE;
    if (strcmp(name, "Backquote") == 0)    return KEY_GRAVE;
    if (strcmp(name, "Comma") == 0)        return KEY_COMMA;
    if (strcmp(name, "Period") == 0)       return KEY_DOT;
    if (strcmp(name, "Slash") == 0)        return KEY_SLASH;
    if (strcmp(name, "ArrowUp") == 0)      return KEY_UP;
    if (strcmp(name, "ArrowDown") == 0)    return KEY_DOWN;
    if (strcmp(name, "ArrowLeft") == 0)    return KEY_LEFT;
    if (strcmp(name, "ArrowRight") == 0)   return KEY_RIGHT;
    if (strcmp(name, "Delete") == 0)       return KEY_DELETE;
    return -1;
}

void load_mechvibes_v2(const char* filename, KeyDef* defs) {
    FILE* f = fopen(filename, "rb");
    if (!f) { perror("Failed to open config.json"); exit(1); }
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);

    char* buf = malloc(len + 1);
    fread(buf, 1, len, f);
    buf[len] = '\0';
    fclose(f);

    char* defs_pos = strstr(buf, "\"definitions\"");
    if (!defs_pos) { fprintf(stderr, "Could not find \"definitions\"\n"); exit(1); }

    char* p = strchr(defs_pos, '{') + 1;
    int loaded_keys = 0;

    while (*p) {
        char* q1 = strchr(p, '"');
        if (!q1) break;
        char* q2 = strchr(q1 + 1, '"');
        if (!q2) break;

        char keyName[64] = {0};
        size_t nameLen = (size_t)(q2 - (q1 + 1));
        if (nameLen >= sizeof(keyName)) nameLen = sizeof(keyName) - 1;
        strncpy(keyName, q1 + 1, nameLen);

        char* timing_key = strstr(q2, "\"timing\"");
        if (!timing_key) break;
        char* outer_arr = strchr(timing_key, '[');
        if (!outer_arr) break;

        int depth = 0;
        char* cur = outer_arr;
        char* outer_end = NULL;
        while (*cur) {
            if (*cur == '[') depth++;
            else if (*cur == ']') {
                depth--;
                if (depth == 0) { outer_end = cur; break; }
            }
            cur++;
        }
        if (!outer_end) break;

        int code = name_to_evdev(keyName);
        if (code >= 0 && code < MAX_KEYS) {
            KeyDef* kd = defs + code;
            char* pair = outer_arr + 1;
            while (pair < outer_end) {
                char* sub_open = strchr(pair, '[');
                if (!sub_open || sub_open >= outer_end) break;
                char* sub_close = strchr(sub_open, ']');
                if (!sub_close || sub_close >= outer_end) break;

                double t1 = 0, t2 = 0;
                if (sscanf(sub_open + 1, "%lf , %lf", &t1, &t2) == 2) {
    if (kd->count < MAX_VARIANTS && t2 > 0) {
        int idx = kd->count++;
        (kd->ranges + idx)->start_ms = t1;
        (kd->ranges + idx)->end_ms = t2; // This is duration_ms
    }
}

                pair = sub_close + 1;
            }
            if (kd->count > 0) loaded_keys++;
        }
        p = outer_end + 1;
    }
    printf("Loaded %d key mappings from config.json.\n", loaded_keys);
    free(buf);
}

int main(int argc, char** argv) {
    const char* dev_path = (argc >= 2) ? *(argv + 1) : "/dev/input/event0";
    srand((unsigned int)time(NULL));

    KeyDef* defs = calloc(MAX_KEYS, sizeof(KeyDef));
    load_mechvibes_v2("config.json", defs);

    int fd = open(dev_path, O_RDONLY);
    if (fd < 0) {
        perror("Failed to open keyboard device");
        return 1;
    }

    ma_engine engine;
    if (ma_engine_init(NULL, &engine) != MA_SUCCESS) {
        fprintf(stderr, "Failed to initialize audio engine.\n");
        close(fd);
        return 1;
    }

    ma_uint32 engineRate = ma_engine_get_sample_rate(&engine);

    ma_sound* voices = calloc(MAX_VOICES, sizeof(ma_sound));
    ma_uint32 fileRate = engineRate;
    for (int i = 0; i < MAX_VOICES; i++) {
        if (ma_sound_init_from_file(&engine, "audio.wav", MA_SOUND_FLAG_DECODE, NULL, NULL, voices + i) != MA_SUCCESS) {
            fprintf(stderr, "Failed to load audio.wav. Run: ffmpeg -i audio.ogg audio.wav\n");
            return 1;
        }
        if (i == 0) {
            ma_sound_get_data_format(voices, NULL, NULL, &fileRate, NULL, 0);
        }
        ma_sound_set_volume(voices + i, 1.0f);
    }

    printf("Active on %s (fileRate=%u, engineRate=%u). Type anywhere...\n", dev_path, fileRate, engineRate);

    struct input_event ev;
    int voice_idx = 0;

    while (read(fd, &ev, sizeof(ev)) == sizeof(ev)) {
        if (ev.type == EV_KEY && ev.value == 1 && ev.code < MAX_KEYS) {
            KeyDef* kd = defs + ev.code;
            if (kd->count == 0 && (defs + KEY_Q)->count > 0) {
                kd = defs + KEY_Q;
            }

            if (kd->count > 0) {
             TimingRange r = *(kd->ranges + (rand() % kd->count));
double dur_ms = r.end_ms;
if (dur_ms <= 0) dur_ms = 150.0;


                ma_sound* s = voices + voice_idx;
                voice_idx = (voice_idx + 1) % MAX_VOICES;

                ma_uint64 startFrame = (ma_uint64)((r.start_ms / 1000.0) * fileRate);
                ma_uint64 nowEngine  = ma_engine_get_time_in_pcm_frames(&engine);
                ma_uint64 durEngine  = (ma_uint64)((dur_ms / 1000.0) * engineRate);

                ma_sound_stop(s);
                ma_sound_seek_to_pcm_frame(s, startFrame);
                ma_sound_set_stop_time_in_pcm_frames(s, nowEngine + durEngine);
                ma_sound_start(s);
            }
        }
    }

    for (int i = 0; i < MAX_VOICES; i++) ma_sound_uninit(voices + i);
    ma_engine_uninit(&engine);
    close(fd);
    free(voices);
    free(defs);
    return 0;
}
