#include "desktop.h"
#include "font.h"
#include "lib.h"
#include "string.h"
#include "timer.h"

static struct gfx_surface *desktop_target = NULL;
static struct desktop_app apps[DESKTOP_MAX_APPS];
static bool exit_requested = false;
static u32 click_count = 0;
static char last_action[48];
static u64 render_count = 0;
static i32 dragging_id = 0;
static i32 drag_offset_x = 0;
static i32 drag_offset_y = 0;
static char key_buffer[16];
static u32 key_length = 0;
static u32 taskbar_buttons[DESKTOP_MAX_APPS];
static bool dirty_valid = false;
static i32 dirty_x = 0;
static i32 dirty_y = 0;
static u32 dirty_width = 0;
static u32 dirty_height = 0;

static void dirty_union(i32 x, i32 y, u32 width, u32 height) {
    if (x < 0) {
        width += (u32)(-x);
        x = 0;
    }
    if (y < 0) {
        height += (u32)(-y);
        y = 0;
    }
    if ((u32)x >= 800 || (u32)y >= 600 || width == 0 || height == 0) {
        return;
    }
    if ((u32)x + width > 800) {
        width = 800 - (u32)x;
    }
    if ((u32)y + height > 600) {
        height = 600 - (u32)y;
    }
    if (!dirty_valid) {
        dirty_valid = true;
        dirty_x = x;
        dirty_y = y;
        dirty_width = width;
        dirty_height = height;
        return;
    }
    i32 right = x + (i32)width;
    i32 bottom = y + (i32)height;
    i32 current_right = dirty_x + (i32)dirty_width;
    i32 current_bottom = dirty_y + (i32)dirty_height;
    if (x < dirty_x) {
        dirty_x = x;
    }
    if (y < dirty_y) {
        dirty_y = y;
    }
    if (right > current_right) {
        current_right = right;
    }
    if (bottom > current_bottom) {
        current_bottom = bottom;
    }
    dirty_width = (u32)(current_right - dirty_x);
    dirty_height = (u32)(current_bottom - dirty_y);
}

void desktop_dirty_reset(void) {
    dirty_valid = false;
}

void desktop_dirty_mark(i32 x, i32 y, u32 width, u32 height) {
    dirty_union(x, y, width, height);
}

void desktop_dirty_mark_full(void) {
    dirty_valid = true;
    dirty_x = 0;
    dirty_y = 0;
    dirty_width = 800;
    dirty_height = 600;
}

bool desktop_dirty_take(i32 *x, i32 *y, u32 *width, u32 *height) {
    if (!dirty_valid) {
        return false;
    }
    if (x != NULL) {
        *x = dirty_x;
    }
    if (y != NULL) {
        *y = dirty_y;
    }
    if (width != NULL) {
        *width = dirty_width;
    }
    if (height != NULL) {
        *height = dirty_height;
    }
    dirty_valid = false;
    return true;
}

static void set_action(const char *text) {
    strncpy(last_action, text, sizeof(last_action) - 1);
    last_action[sizeof(last_action) - 1] = 0;
}

static void icon_rect(u32 index, i32 *x, i32 *y) {
    *x = 20;
    *y = DESKTOP_STATUS_HEIGHT + 18 + (i32)index * (DESKTOP_ICON_HEIGHT + 10);
}

static void taskbar_button_rect(u32 index, i32 *x, i32 *y, u32 *width) {
    *x = 96 + (i32)index * 132;
    *y = 600 - DESKTOP_TASKBAR_HEIGHT + 6;
    *width = 124;
}

static void draw_icon(u32 index) {
    i32 x = 0;
    i32 y = 0;
    icon_rect(index, &x, &y);
    u32 body = 0x00D9453DU;
    if (index == 1) {
        body = 0x002E9E5BU;
    } else if (index == 2) {
        body = 0x002F6FB5U;
    } else if (index == 3) {
        body = 0x007B4FA0U;
    }
    u32 body_height = DESKTOP_ICON_HEIGHT - 20;
    gfx_fill_round_rect_alpha(desktop_target, x + 3, y + 4, DESKTOP_ICON_WIDTH, body_height, 10,
                              0x00000000U, 44);
    gfx_fill_round_rect(desktop_target, x, y, DESKTOP_ICON_WIDTH, body_height, 10,
                        DESKTOP_COLOR_ICON_BODY);
    i32 inner_x = x + 16;
    i32 inner_y = y + 8;
    i32 inner_width = DESKTOP_ICON_WIDTH - 32;
    i32 inner_height = DESKTOP_ICON_HEIGHT - 36;
    gfx_fill_round_rect(desktop_target, inner_x, inner_y, (u32)inner_width, (u32)inner_height, 7, body);
    if (index == 0) {
        gfx_fill_round_rect(desktop_target, inner_x + 18, inner_y + 6, 20, 26, 3, 0x00FFFFFFU);
        gfx_fill_rect(desktop_target, inner_x + 22, inner_y + 12, 12, 2, body);
        gfx_fill_rect(desktop_target, inner_x + 22, inner_y + 17, 12, 2, body);
        gfx_fill_rect(desktop_target, inner_x + 22, inner_y + 22, 8, 2, body);
    } else if (index == 1) {
        font_draw_text(desktop_target, inner_x + 18, inner_y + 10, ">_", 0x00FFFFFFU);
    } else if (index == 2) {
        gfx_fill_round_rect(desktop_target, inner_x + 12, inner_y + 22, 7, 10, 2, 0x00FFFFFFU);
        gfx_fill_round_rect(desktop_target, inner_x + 24, inner_y + 16, 7, 16, 2, 0x00FFFFFFU);
        gfx_fill_round_rect(desktop_target, inner_x + 36, inner_y + 9, 7, 23, 2, 0x00FFFFFFU);
    } else {
        gfx_line(desktop_target, inner_x + 16, inner_y + 12, inner_x + 40, inner_y + 26, 0x00FFFFFFU);
        gfx_line(desktop_target, inner_x + 40, inner_y + 12, inner_x + 16, inner_y + 26, 0x00FFFFFFU);
    }
    u32 label_width = text_width_cn(apps[index].label);
    draw_text_cn(desktop_target, x + (i32)(DESKTOP_ICON_WIDTH - label_width) / 2,
                 y + DESKTOP_ICON_HEIGHT - 17, apps[index].label, DESKTOP_COLOR_ICON_TEXT);
}

static void draw_status_bar(void) {
    gfx_fill_round_rect(desktop_target, 0, 0, 800, DESKTOP_STATUS_HEIGHT, 8, DESKTOP_COLOR_STATUS);
    gfx_fill_round_rect(desktop_target, 8, 4, 136, 20, 8, 0x002A4056U);
    draw_text_cn(desktop_target, 16, 6, "Z-OS 0.6 桌面", 0x00F4F8FFU);
    gfx_fill_round_rect(desktop_target, 300, 10, 8, 8, 4, 0x0037C26AU);
    draw_text_cn(desktop_target, 314, 6, "存储在线", 0x00C8D4E4U);
    u64 seconds = timer_uptime_ms() / 1000;
    char clock_text[32];
    ksnprintf(clock_text, sizeof(clock_text), "运行 %llu 秒", seconds);
    gfx_fill_round_rect(desktop_target, 636, 4, 156, 20, 8, 0x002A4056U);
    draw_text_cn(desktop_target, 646, 6, clock_text, DESKTOP_COLOR_ICON_TEXT);
}

static void draw_taskbar(void) {
    i32 top = 600 - DESKTOP_TASKBAR_HEIGHT;
    gfx_fill_round_rect(desktop_target, 0, top, 800, DESKTOP_TASKBAR_HEIGHT, 10, DESKTOP_COLOR_TASKBAR);
    gfx_fill_round_rect(desktop_target, 8, top + 6, 76, DESKTOP_TASKBAR_HEIGHT - 12, 8, 0x002F6FB5U);
    font_draw_text(desktop_target, 30, top + 10, "Z-OS", 0x00F4F8FFU);
    for (u32 index = 0; index < DESKTOP_MAX_APPS; index++) {
        i32 x = 0;
        i32 y = 0;
        u32 width = 0;
        taskbar_button_rect(index, &x, &y, &width);
        taskbar_buttons[index] = apps[index].open ? apps[index].id : 0;
        u32 color = apps[index].open ? 0x003A4C60U : 0x0026303CU;
        gfx_fill_round_rect(desktop_target, x, y, width, DESKTOP_TASKBAR_HEIGHT - 12, 6, color);
        u32 label_width = text_width_cn(apps[index].label);
        draw_text_cn(desktop_target, x + (i32)(width - label_width) / 2, y + 4,
                     apps[index].label, DESKTOP_COLOR_ICON_TEXT);
    }
    gfx_fill_round_rect(desktop_target, 700, top + 6, 92, DESKTOP_TASKBAR_HEIGHT - 12, 8, 0x00C43B3BU);
    draw_text_cn(desktop_target, 730, top + 10, "退出", 0x00FFFFFFU);
}

void desktop_init(struct gfx_surface *surface) {
    desktop_target = surface;
    desktop_dirty_reset();
    exit_requested = false;
    click_count = 0;
    render_count = 0;
    dragging_id = 0;
    key_length = 0;
    memset(key_buffer, 0, sizeof(key_buffer));
    memset(last_action, 0, sizeof(last_action));
    memset(taskbar_buttons, 0, sizeof(taskbar_buttons));
    wm_init();
    apps[0].name = "Files";
    apps[0].label = "文件";
    apps[0].title = "文件";
    apps[0].width = 360;
    apps[0].height = 240;
    apps[1].name = "Terminal";
    apps[1].label = "终端";
    apps[1].title = "终端";
    apps[1].width = 380;
    apps[1].height = 220;
    apps[2].name = "Monitor";
    apps[2].label = "监控";
    apps[2].title = "系统监控";
    apps[2].width = 340;
    apps[2].height = 200;
    apps[3].name = "Exit";
    apps[3].label = "退出";
    apps[3].title = "退出";
    apps[3].width = 200;
    apps[3].height = 120;
    for (u32 index = 0; index < DESKTOP_MAX_APPS; index++) {
        apps[index].id = 0;
        apps[index].open = false;
        apps[index].visible = false;
    }
}

void desktop_set_surface(struct gfx_surface *surface) {
    desktop_target = surface;
}

struct gfx_surface *desktop_surface(void) {
    return desktop_target;
}

u32 desktop_status_bar_pixel(void) {
    return DESKTOP_COLOR_STATUS;
}

u32 desktop_taskbar_pixel(void) {
    return DESKTOP_COLOR_TASKBAR;
}

u32 desktop_wallpaper_pixel(void) {
    return DESKTOP_COLOR_WALLPAPER;
}

u32 desktop_window_count(void) {
    return wm_count();
}

u32 desktop_click_count(void) {
    return click_count;
}

const char *desktop_last_action(void) {
    return last_action;
}

u64 desktop_render_count(void) {
    return render_count;
}

i32 desktop_dragging_id(void) {
    return dragging_id;
}

u32 desktop_app_id(u32 index) {
    if (index >= DESKTOP_MAX_APPS) {
        return 0;
    }
    return apps[index].id;
}

bool desktop_app_is_open(u32 index) {
    return index < DESKTOP_MAX_APPS && apps[index].open;
}

bool desktop_icon_at(i32 x, i32 y, u32 *index) {
    for (u32 local = 0; local < DESKTOP_ICON_COUNT; local++) {
        i32 left = 0;
        i32 top = 0;
        icon_rect(local, &left, &top);
        if (x >= left && x < left + DESKTOP_ICON_WIDTH &&
            y >= top && y < top + DESKTOP_ICON_HEIGHT) {
            if (index != NULL) {
                *index = local;
            }
            return true;
        }
    }
    return false;
}

bool desktop_taskbar_exit_hit(i32 x, i32 y) {
    i32 top = 600 - DESKTOP_TASKBAR_HEIGHT;
    return x >= 700 && x < 792 && y >= top + 6 && y < top + DESKTOP_TASKBAR_HEIGHT - 6;
}

bool desktop_taskbar_button_hit(i32 x, i32 y, u32 *index) {
    for (u32 local = 0; local < DESKTOP_MAX_APPS; local++) {
        i32 left = 0;
        i32 top = 0;
        u32 width = 0;
        taskbar_button_rect(local, &left, &top, &width);
        if (x >= left && x < left + (i32)width && y >= top && y < top + DESKTOP_TASKBAR_HEIGHT - 12) {
            if (index != NULL) {
                *index = local;
            }
            return true;
        }
    }
    return false;
}

static void fill_window_body(struct wm_window *window) {
    if (window == NULL) {
        return;
    }
    gfx_clear(&window->surface, DESKTOP_COLOR_WINDOW_BODY);
}

static void paint_files_window(struct wm_window *window) {
    if (window == NULL) {
        return;
    }
    fill_window_body(window);
    gfx_fill_round_rect(&window->surface, 10, 30, 340, 22, 6, 0x00DCE4EEU);
    draw_text_cn(&window->surface, 16, 33, "磁盘 /", 0x00203040U);
    gfx_fill_round_rect(&window->surface, 12, 62, 10, 12, 2, 0x002F6FB5U);
    font_draw_text(&window->surface, 28, 60, "persist.txt", 0x00203040U);
    draw_text_cn(&window->surface, 28, 78, "持久化配置", 0x004A5A6AU);
    gfx_fill_round_rect(&window->surface, 12, 100, 10, 12, 2, 0x002E9E5BU);
    font_draw_text(&window->surface, 28, 98, "readme.txt", 0x00203040U);
    draw_text_cn(&window->surface, 28, 116, "说明文档", 0x004A5A6AU);
    gfx_fill_rect(&window->surface, 10, 142, 340, 2, 0x00C8D4E4U);
    draw_text_cn(&window->surface, 10, 152, "ZFS 已挂载 / ATA 主盘", 0x004A5A6AU);
    draw_text_cn(&window->surface, 10, 196, "双击图标打开应用", 0x004A5A6AU);
}

static void paint_terminal_window(struct wm_window *window) {
    if (window == NULL) {
        return;
    }
    fill_window_body(window);
    gfx_fill_round_rect(&window->surface, 8, 26, 364, 186, 6, 0x00101820U);
    draw_text_cn(&window->surface, 14, 34, "z-os:/# 图形界面", 0x00B9E6A0U);
    draw_text_cn(&window->surface, 14, 56, "桌面服务已启动", 0x00B9E6A0U);
    draw_text_cn(&window->surface, 14, 78, "ATA 与 ZFS 在线", 0x00B9E6A0U);
    draw_text_cn(&window->surface, 14, 100, "鼠标事件已接入", 0x00B9E6A0U);
    draw_text_cn(&window->surface, 14, 122, "输入 exit 退出", 0x00B9E6A0U);
    gfx_fill_round_rect(&window->surface, 14, 148, 8, 14, 2, 0x00B9E6A0U);
}

static void paint_monitor_window(struct wm_window *window) {
    if (window == NULL) {
        return;
    }
    fill_window_body(window);
    gfx_fill_round_rect(&window->surface, 12, 34, 316, 16, 6, 0x00D9453DU);
    draw_text_cn(&window->surface, 18, 36, "处理器", 0x00FFFFFFU);
    font_draw_text(&window->surface, 296, 36, "32%", 0x00FFFFFFU);
    gfx_fill_round_rect(&window->surface, 12, 54, 220, 16, 6, 0x002E9E5BU);
    draw_text_cn(&window->surface, 18, 56, "内存", 0x00FFFFFFU);
    font_draw_text(&window->surface, 200, 56, "48%", 0x00FFFFFFU);
    gfx_fill_round_rect(&window->surface, 12, 74, 260, 16, 6, 0x002F6FB5U);
    draw_text_cn(&window->surface, 18, 76, "显存", 0x00FFFFFFU);
    font_draw_text(&window->surface, 240, 76, "64%", 0x00FFFFFFU);
    draw_text_cn(&window->surface, 12, 100, "处理器 空闲", 0x00203040U);
    draw_text_cn(&window->surface, 12, 120, "内存 8 MiB 堆", 0x00203040U);
    draw_text_cn(&window->surface, 12, 140, "帧缓冲 800x600", 0x00203040U);
}

static void paint_app(u32 index, struct wm_window *window) {
    if (index == 0) {
        paint_files_window(window);
    } else if (index == 1) {
        paint_terminal_window(window);
    } else if (index == 2) {
        paint_monitor_window(window);
    } else {
        fill_window_body(window);
        draw_text_cn(&window->surface, 16, 40, "点击退出按钮返回终端", 0x00203040U);
        gfx_fill_round_rect(&window->surface, 40, 82, 120, 34, 8, 0x00C43B3BU);
        draw_text_cn(&window->surface, 84, 91, "退出", 0x00FFFFFFU);
    }
}

int desktop_open_app(u32 index) {
    if (index >= DESKTOP_MAX_APPS) {
        return -1;
    }
    if (index == 3) {
        exit_requested = true;
        set_action("exit requested");
        return 0;
    }
    if (apps[index].open) {
        wm_raise(apps[index].id);
        wm_set_visible(apps[index].id, true);
        desktop_dirty_mark_full();
        return 0;
    }
    i32 x = 150 + (i32)index * 40;
    i32 y = 60 + (i32)index * 30;
    struct wm_window *window = wm_create(x, y, apps[index].width, apps[index].height, DESKTOP_COLOR_WINDOW_BODY);
    if (window == NULL) {
        return -1;
    }
    wm_set_title(window, apps[index].title);
    paint_app(index, window);
    apps[index].id = window->id;
    apps[index].open = true;
    apps[index].visible = true;
    desktop_dirty_mark_full();
    char action[48];
    ksnprintf(action, sizeof(action), "opened %s", apps[index].name);
    set_action(action);
    return 0;
}

int desktop_close_app(u32 index) {
    if (index >= DESKTOP_MAX_APPS || !apps[index].open) {
        return -1;
    }
    wm_destroy(apps[index].id);
    apps[index].open = false;
    apps[index].visible = false;
    apps[index].id = 0;
    desktop_dirty_mark_full();
    set_action("window closed");
    return 0;
}

void desktop_open_window_for_test(u32 index) {
    desktop_open_app(index);
}

void desktop_render(void) {
    if (desktop_target == NULL || !desktop_target->valid) {
        return;
    }
    gfx_clear(desktop_target, DESKTOP_COLOR_WALLPAPER);
    for (u32 index = 0; index < DESKTOP_ICON_COUNT; index++) {
        draw_icon(index);
    }
    wm_compose(desktop_target);
    draw_status_bar();
    draw_taskbar();
    render_count++;
}

bool desktop_handle_mouse(const struct mouse_event *event) {
    if (event == NULL) {
        return false;
    }
    if (event->type == MOUSE_EVENT_MOVE) {
        if (dragging_id != 0) {
            struct wm_window *window = wm_find((u32)dragging_id);
            if (window != NULL) {
                i32 old_x = window->x;
                i32 old_y = window->y;
                u32 width = window->width;
                u32 height = window->height;
                wm_move_to((u32)dragging_id, event->x - drag_offset_x,
                           event->y - drag_offset_y);
                if (window->x != old_x || window->y != old_y) {
                    dirty_union(old_x - 2, old_y - 2, width + 24, height + 28);
                    dirty_union(window->x - 2, window->y - 2, width + 24, height + 28);
                    set_action("window dragged");
                    return true;
                }
            }
        }
        return false;
    }
    if (event->type != MOUSE_EVENT_BUTTON) {
        return false;
    }
    bool pressed = (event->buttons & MOUSE_BUTTON_LEFT) != 0;
    if (!pressed) {
        if (dragging_id != 0) {
            dragging_id = 0;
            set_action("window moved");
        }
        return false;
    }
    click_count++;
    i32 x = event->x;
    i32 y = event->y;
    if (desktop_taskbar_exit_hit(x, y)) {
        exit_requested = true;
        set_action("exit requested");
        return true;
    }
    u32 app_index = 0;
    if (desktop_taskbar_button_hit(x, y, &app_index) && apps[app_index].open) {
        if (apps[app_index].visible) {
            wm_set_visible(apps[app_index].id, false);
            apps[app_index].visible = false;
            desktop_dirty_mark_full();
            set_action("window hidden");
        } else {
            wm_set_visible(apps[app_index].id, true);
            apps[app_index].visible = true;
            wm_raise(apps[app_index].id);
            desktop_dirty_mark_full();
            set_action("window shown");
        }
        return true;
    }
    if (desktop_icon_at(x, y, &app_index)) {
        desktop_open_app(app_index);
        return true;
    }
    if (y < DESKTOP_STATUS_HEIGHT || y >= 600 - DESKTOP_TASKBAR_HEIGHT) {
        return false;
    }
    struct wm_window *window = wm_window_at_point(x, y);
    if (window == NULL) {
        return false;
    }
    u32 id = window->id;
    i32 window_index = -1;
    for (u32 local = 0; local < DESKTOP_MAX_APPS; local++) {
        if (apps[local].open && apps[local].id == id) {
            window_index = (i32)local;
            break;
        }
    }
    if (wm_close_hit(window, x, y)) {
        if (window_index >= 0) {
            desktop_close_app((u32)window_index);
        } else {
            wm_destroy(id);
        }
        return true;
    }
    wm_raise(id);
    if (wm_title_hit(window, x, y)) {
        dragging_id = (i32)id;
        drag_offset_x = x - window->x;
        drag_offset_y = y - window->y;
        desktop_dirty_mark_full();
        set_action("window drag started");
        return true;
    }
    desktop_dirty_mark_full();
    set_action("window focused");
    return true;
}

bool desktop_handle_key(char key) {
    if (key == 27) {
        exit_requested = true;
        set_action("exit requested");
        return true;
    }
    if (key == '\n' || key == '\r') {
        key_buffer[key_length] = 0;
        if (strcmp(key_buffer, "exit") == 0 || strcmp(key_buffer, "quit") == 0) {
            exit_requested = true;
            set_action("exit requested");
        } else if (strcmp(key_buffer, "close") == 0) {
            for (u32 index = 0; index < DESKTOP_MAX_APPS; index++) {
                if (apps[index].open) {
                    desktop_close_app(index);
                    break;
                }
            }
        } else if (strcmp(key_buffer, "gui") == 0) {
            set_action("gui already active");
        } else if (key_length > 0) {
            set_action("command entered");
        }
        key_length = 0;
        key_buffer[0] = 0;
        return true;
    }
    if (key >= '1' && key <= '4' && key_length == 0) {
        desktop_open_app((u32)(key - '1'));
        return true;
    }
    if (key >= 32 && key <= 126 && key_length + 1 < sizeof(key_buffer)) {
        key_buffer[key_length++] = key;
        return true;
    }
    return false;
}

void desktop_request_exit(void) {
    exit_requested = true;
}

bool desktop_should_exit(void) {
    return exit_requested;
}
