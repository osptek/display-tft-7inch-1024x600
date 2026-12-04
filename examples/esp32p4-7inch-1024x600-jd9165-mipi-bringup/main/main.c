/*
 * JD9165BA + BOE 7.0" (1024x600) MIPI-DSI 2-lane 点屏 Demo
 *
 * 硬件连接（参见 reference/ 原理图，J6 FPC1.0-15P 面板线 + P4 demo board 主板 MIPI 接口）:
 *   面板线缆 (J6, FPC1.0-15P):
 *     Pin2/3   : DSI_D1_N / DSI_D1_P
 *     Pin5/6   : DSI_CLK_N / DSI_CLK_P
 *     Pin8/9   : DSI_D0_N / DSI_D0_P
 *     Pin11/12 : CTP I2C_SCL(GPIO8) / I2C_SDA(GPIO7)
 *     Pin14/15 : +3V3 (经 22uF 滤波)
 *
 *   主板 MIPI 接口 (J3, 0.5mm FPC, P4 demo board):
 *     GPIO5    : LCD_RST
 *     GPIO4    : LCD_TE
 *     GPIO20   : 背光 boost(SY7200) 使能，高电平开背光
 *     GPIO21   : CTP_INT（触摸中断，GT1151）
 *     GPIO6    : CTP_RST（触摸复位，GT1151）
 *     GPIO7/8  : CTP I2C SDA/SCL（触摸，GT1151）
 */

#include <inttypes.h>
#include "esp_err.h"
#include "esp_log.h"
#include "esp_check.h"
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_timer.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_ldo_regulator.h"
#include "esp_lvgl_port.h"
#include "lv_demos.h"

#include "esp_lcd_jd9165.h"
#include "jd9165_init_cmds.h"
#include "esp_lcd_touch_gt1151.h"

/* LCD size - JD9165BA 1024x600 */
#define EXAMPLE_LCD_H_RES   (1024)
#define EXAMPLE_LCD_V_RES   (600)

#if LV_COLOR_DEPTH == 16
#define MIPI_DPI_PX_FORMAT  (LCD_COLOR_FMT_RGB565)
#define BSP_LCD_COLOR_DEPTH (16)
#define LV_COLOR_FORMAT     LV_COLOR_FORMAT_RGB565
#elif LV_COLOR_DEPTH == 24
#define MIPI_DPI_PX_FORMAT  (LCD_COLOR_FMT_RGB888)
#define BSP_LCD_COLOR_DEPTH (24)
#define LV_COLOR_FORMAT     LV_COLOR_FORMAT_RGB888
#endif

// "VDD_MIPI_DPHY" 应供电 2.5V，可从内部 LDO 稳压器获取
#define EXAMPLE_MIPI_DSI_PHY_PWR_LDO_CHAN       3  // LDO_VO3 连接至 VDD_MIPI_DPHY
#define EXAMPLE_MIPI_DSI_PHY_PWR_LDO_VOLTAGE_MV 2500

// 来自 P4 demo board 主板原理图的实际 GPIO 分配
#define EXAMPLE_PIN_NUM_LCD_RST      (5)   // LCD_RST
#define EXAMPLE_PIN_NUM_LCD_TE       (4)   // LCD_TE
#define EXAMPLE_PIN_NUM_BK_LIGHT     (20)  // 背光 boost(SY7200) 使能
#define EXAMPLE_LCD_BK_LIGHT_ON_LEVEL  (1)
#define EXAMPLE_LCD_BK_LIGHT_OFF_LEVEL (!EXAMPLE_LCD_BK_LIGHT_ON_LEVEL)

/* Touch (GT1151, I2C) */
#define EXAMPLE_TOUCH_I2C_NUM       (0)
#define EXAMPLE_TOUCH_I2C_CLK_HZ    (400000)
#define EXAMPLE_TOUCH_I2C_SCL       (GPIO_NUM_8)
#define EXAMPLE_TOUCH_I2C_SDA       (GPIO_NUM_7)
#define EXAMPLE_TOUCH_RST           (GPIO_NUM_6)
#define EXAMPLE_TOUCH_INT           (GPIO_NUM_21)

static const char *TAG = "jd9165_example";

/* LCD IO and panel */
static esp_lcd_panel_handle_t lcd_panel = NULL;
static esp_lcd_panel_io_handle_t io_handle = NULL;

/* Touch */
static esp_lcd_touch_handle_t touch_handle = NULL;

/* LVGL display and touch */
static lv_display_t *lvgl_disp = NULL;
static lv_indev_t *lvgl_touch_indev = NULL;

static void example_bsp_enable_dsi_phy_power(void)
{
    // 打开 MIPI DSI PHY 的电源，使其从"无电"状态进入"关机"状态
    esp_ldo_channel_handle_t ldo_mipi_phy = NULL;
    esp_ldo_channel_config_t ldo_mipi_phy_config = {
        .chan_id = EXAMPLE_MIPI_DSI_PHY_PWR_LDO_CHAN,
        .voltage_mv = EXAMPLE_MIPI_DSI_PHY_PWR_LDO_VOLTAGE_MV,
    };
    ESP_ERROR_CHECK(esp_ldo_acquire_channel(&ldo_mipi_phy_config, &ldo_mipi_phy));
    ESP_LOGI(TAG, "MIPI DSI PHY Powered on");
}

static void example_bsp_init_lcd_backlight(void)
{
#if EXAMPLE_PIN_NUM_BK_LIGHT >= 0
    gpio_config_t bk_gpio_config = {
        .mode = GPIO_MODE_OUTPUT,
        .pin_bit_mask = 1ULL << EXAMPLE_PIN_NUM_BK_LIGHT,
    };
    ESP_ERROR_CHECK(gpio_config(&bk_gpio_config));
#endif
}

static void example_bsp_set_lcd_backlight(uint32_t level)
{
#if EXAMPLE_PIN_NUM_BK_LIGHT >= 0
    gpio_set_level(EXAMPLE_PIN_NUM_BK_LIGHT, level);
#endif
}

static void example_bsp_init_lcd_te(void)
{
#if EXAMPLE_PIN_NUM_LCD_TE >= 0
    gpio_config_t te_gpio_config = {
        .mode = GPIO_MODE_INPUT,
        .pin_bit_mask = 1ULL << EXAMPLE_PIN_NUM_LCD_TE,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&te_gpio_config));
#endif
}

static esp_err_t app_lcd_init(void)
{
    esp_err_t ret = ESP_OK;

    example_bsp_enable_dsi_phy_power();
    example_bsp_init_lcd_backlight();
    example_bsp_init_lcd_te();
    example_bsp_set_lcd_backlight(EXAMPLE_LCD_BK_LIGHT_OFF_LEVEL);

    // 创建 MIPI DSI 总线（2 data lane, 750Mbps/lane，与 JD9165 驱动组件默认值一致）
    ESP_LOGI(TAG, "Initialize MIPI DSI bus");
    esp_lcd_dsi_bus_handle_t mipi_dsi_bus = NULL;
    esp_lcd_dsi_bus_config_t bus_config = JD9165_PANEL_BUS_DSI_2CH_CONFIG();
    ESP_GOTO_ON_ERROR(esp_lcd_new_dsi_bus(&bus_config, &mipi_dsi_bus), err, TAG, "DSI bus init failed");

    // 使用 DBI 接口发送 LCD 命令和参数
    ESP_LOGI(TAG, "Install panel IO");
    esp_lcd_dbi_io_config_t dbi_config = JD9165_PANEL_IO_DBI_CONFIG();
    ESP_GOTO_ON_ERROR(esp_lcd_new_panel_io_dbi(mipi_dsi_bus, &dbi_config, &io_handle), err, TAG, "DBI IO init failed");

    // 创建 JD9165 控制面板（1024x600 @ 60Hz）
    ESP_LOGI(TAG, "Install JD9165 panel driver");
    const esp_lcd_dpi_panel_config_t dpi_config = JD9165_1024_600_PANEL_60HZ_DPI_CONFIG_CF(MIPI_DPI_PX_FORMAT);
    jd9165_vendor_config_t vendor_config = {
        .init_cmds = jd9165_lcd_init_cmds,
        .init_cmds_size = jd9165_lcd_init_cmds_size,
        .mipi_config = {
            .dsi_bus = mipi_dsi_bus,
            .dpi_config = &dpi_config,
        },
    };
    const esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = EXAMPLE_PIN_NUM_LCD_RST,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = BSP_LCD_COLOR_DEPTH,
        .vendor_config = &vendor_config,
    };
    ESP_GOTO_ON_ERROR(esp_lcd_new_panel_jd9165(io_handle, &panel_config, &lcd_panel), err, TAG, "JD9165 panel create failed");
    ESP_GOTO_ON_ERROR(esp_lcd_panel_reset(lcd_panel), err, TAG, "panel reset failed");
    ESP_GOTO_ON_ERROR(esp_lcd_panel_init(lcd_panel), err, TAG, "panel init failed");
    ESP_GOTO_ON_ERROR(esp_lcd_panel_disp_on_off(lcd_panel, true), err, TAG, "panel on failed");

    // 打开背光
    example_bsp_set_lcd_backlight(EXAMPLE_LCD_BK_LIGHT_ON_LEVEL);

    return ret;

err:
    if (lcd_panel) {
        esp_lcd_panel_del(lcd_panel);
        lcd_panel = NULL;
    }
    return ret;
}

/*
 * GT1151 的 I2C 从地址不是固定的，而是在硬件复位瞬间由 INT 引脚电平“锁存”选出来的：
 *   复位期间 INT = 高 -> 芯片地址选 0x14
 *   复位期间 INT = 低 -> 芯片地址选 0x5D
 * 这是 Goodix 官方驱动 (reference/gt1x_driver-Beta-v1.9.3/gt1x_generic.c:
 * gt1x_select_addr() + gt1x_reset_guitar()) 里明确的时序：
 *   RST=0, INT=选址电平, 保持 >=3ms -> RST=1, 保持 >=2ms
 *   -> 再等 >=6ms (实现用 8ms)
 *   -> 再等 50ms 让芯片固件完全启动，之后才能做 I2C 通信
 * 官方 esp_lcd_touch_gt1151 组件自带的复位函数只是简单拉一下 RST 并等 20ms，
 * 既没有按时序驱动 INT 选址，等待时间也不够，这正是之前两个地址都读不到合法
 * Product ID 的根本原因。这里手动实现这段复位+选址时序，然后在调用官方组件时
 * 把 rst_gpio_num 设为 GPIO_NUM_NC，让它跳过自己那段不完整的复位，只做后续的
 * I2C 读写。
 */
static void gt1151_hw_reset_select_addr(bool select_addr_0x14)
{
    gpio_config_t rst_conf = {
        .pin_bit_mask = 1ULL << EXAMPLE_TOUCH_RST,
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_config(&rst_conf);
    gpio_config_t int_conf = {
        .pin_bit_mask = 1ULL << EXAMPLE_TOUCH_INT,
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_config(&int_conf);

    /* gt1x_select_addr() */
    gpio_set_level(EXAMPLE_TOUCH_RST, 0);
    gpio_set_level(EXAMPLE_TOUCH_INT, select_addr_0x14 ? 1 : 0);
    vTaskDelay(pdMS_TO_TICKS(3));   // 保持 >=3ms
    gpio_set_level(EXAMPLE_TOUCH_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(2));   // 保持 >=2ms

    /* gt1x_reset_guitar() 剩余部分 */
    vTaskDelay(pdMS_TO_TICKS(8));   // 必须 >=6ms
    vTaskDelay(pdMS_TO_TICKS(50));  // 等待固件启动完成

    /* 释放 INT 为输入，交给后续的中断/数据读取逻辑使用 */
    gpio_set_direction(EXAMPLE_TOUCH_INT, GPIO_MODE_INPUT);
}

/*
 * 替换 esp_lcd_touch_gt1151 组件自带的 read_data。
 *
 * GT1151 的 0x814E 状态寄存器：bit7 = buffer status（1 表示有一帧新坐标可读），低 4 位 = 触摸点数。
 * 官方组件不看 bit7，只要低 4 位为 0 就当成"没有触摸"，而读完又会把寄存器清 0。
 * 我们用 10ms 轮询（见 app_lvgl_init），比 GT1151 自身出帧周期（约 10~16ms）还快，
 * 所以滑动过程中经常读到 "还没出新帧" 的 0x00，被当成松手 → LVGL 看到的是
 * 按下/松开/按下/松开……一串短按，滑动就被识别成了快速连点。
 *
 * 这里的做法：bit7=0 时不更新，保持上一帧的状态；只有 bit7=1 且点数为 0 才算真正松手。
 * 另外如果按住状态下超过 GT1151_HOLD_TIMEOUT_MS 都没有新帧（漏掉了松手帧），也强制松手。
 * 校验和错误同样只丢弃这一帧，不返回错误（esp_lvgl_port 对返回值是 ESP_ERROR_CHECK，会直接 abort）。
 */
#define GT1151_READ_XY_REG          (0x814E)
#define GT1151_HOLD_TIMEOUT_MS      (100)

static esp_err_t gt1151_read_data_hold(esp_lcd_touch_handle_t tp)
{
    static uint8_t last_points = 0;
    static esp_lcd_touch_point_data_t last_coords[CONFIG_ESP_LCD_TOUCH_MAX_POINTS];
    static int64_t last_frame_us = 0;

    uint8_t buf[1 + 8 * 10 + 2];
    bool new_frame = false;

    if (esp_lcd_panel_io_rx_param(tp->io, GT1151_READ_XY_REG, buf, 1) == ESP_OK && (buf[0] & 0x80)) {
        uint8_t cnt = buf[0] & 0x0F;
        if (cnt == 0) {
            last_points = 0;
            new_frame = true;
        } else if (cnt <= 10) {
            int len = 1 + 8 * cnt + 2;
            if (esp_lcd_panel_io_rx_param(tp->io, GT1151_READ_XY_REG, buf, len) == ESP_OK) {
                uint8_t checksum = 0;
                for (int i = 0; i < len; i++) {
                    checksum += buf[i];
                }
                if (checksum == 0) {
                    if (cnt > CONFIG_ESP_LCD_TOUCH_MAX_POINTS) {
                        cnt = CONFIG_ESP_LCD_TOUCH_MAX_POINTS;
                    }
                    for (int i = 0; i < cnt; i++) {
                        const uint8_t *rec = &buf[1 + 8 * i];
                        last_coords[i].track_id = rec[0] & 0x0F;
                        last_coords[i].x = rec[1] | (rec[2] << 8);
                        last_coords[i].y = rec[3] | (rec[4] << 8);
                        last_coords[i].strength = rec[5] | (rec[6] << 8);
                    }
                    last_points = cnt;
                    new_frame = true;
                }
            }
        }
        /* 告诉 GT1151 这一帧已读走 */
        esp_lcd_panel_io_tx_param(tp->io, GT1151_READ_XY_REG, (uint8_t[]){0}, 1);
    }

    int64_t now = esp_timer_get_time();
    if (new_frame) {
        last_frame_us = now;
    } else if (last_points && (now - last_frame_us) > GT1151_HOLD_TIMEOUT_MS * 1000) {
        last_points = 0;
    }

    portENTER_CRITICAL(&tp->data.lock);
    tp->data.points = last_points;
    memcpy(tp->data.coords, last_coords, sizeof(last_coords));
    portEXIT_CRITICAL(&tp->data.lock);

    return ESP_OK;
}

static esp_err_t app_touch_init(void)
{
    /* Initialize I2C master bus */
    const i2c_master_bus_config_t i2c_bus_config = {
        .i2c_port = EXAMPLE_TOUCH_I2C_NUM,
        .sda_io_num = EXAMPLE_TOUCH_I2C_SDA,
        .scl_io_num = EXAMPLE_TOUCH_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    i2c_master_bus_handle_t i2c_bus = NULL;
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&i2c_bus_config, &i2c_bus), TAG, "I2C initialization failed");

    /* Initialize GT1151 touch HW.
     * rst_gpio_num 设为 GPIO_NUM_NC：复位已经由 gt1151_hw_reset_select_addr() 手动完成，
     * 这里不要让组件自己的 touch_gt1151_reset() 再复位一次（会把我们选好的地址弄丢）。 */
    const esp_lcd_touch_config_t tp_cfg = {
        .x_max = EXAMPLE_LCD_H_RES,
        .y_max = EXAMPLE_LCD_V_RES,
        .rst_gpio_num = GPIO_NUM_NC,
        .int_gpio_num = EXAMPLE_TOUCH_INT,
        .levels = {
            .reset = 0,
            .interrupt = 0,
        },
        .flags = {
            .swap_xy = 0,
            .mirror_x = 0,
            .mirror_y = 0,
        },
    };

    // addr 0x14 <-> 复位期间 INT=1；addr 0x5D <-> 复位期间 INT=0。
    // 每次尝试新地址前都要重新走一遍硬件复位+选址时序，因为地址是在复位瞬间锁存的。
    struct {
        uint8_t addr;
        bool select_addr_0x14;
    } candidates[] = {
        { ESP_LCD_TOUCH_IO_I2C_GT1151_ADDRESS, true },   // 0x14
        { 0x5D, false },
    };
    esp_err_t ret = ESP_FAIL;

    for (int i = 0; i < (int)(sizeof(candidates) / sizeof(candidates[0])); i++) {
        gt1151_hw_reset_select_addr(candidates[i].select_addr_0x14);

        esp_lcd_panel_io_i2c_config_t tp_io_config = ESP_LCD_TOUCH_IO_I2C_GT1151_CONFIG();
        tp_io_config.dev_addr = candidates[i].addr;
        tp_io_config.scl_speed_hz = EXAMPLE_TOUCH_I2C_CLK_HZ;

        for (int retry = 0; retry < 3; retry++) {
            esp_lcd_panel_io_handle_t tp_io_handle = NULL;
            ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_i2c(i2c_bus, &tp_io_config, &tp_io_handle), TAG,
                                 "touch panel IO init failed");

            ret = esp_lcd_touch_new_i2c_gt1151(tp_io_handle, &tp_cfg, &touch_handle);
            if (ret == ESP_OK) {
                ESP_LOGI(TAG, "GT1151 found at I2C addr 0x%02X", candidates[i].addr);
                touch_handle->read_data = gt1151_read_data_hold;
                return ESP_OK;
            }

            esp_lcd_panel_io_del(tp_io_handle);
            touch_handle = NULL;
            vTaskDelay(pdMS_TO_TICKS(20));
        }
        ESP_LOGW(TAG, "GT1151 not responding at I2C addr 0x%02X", candidates[i].addr);
    }

    return ret;
}

static esp_err_t app_lvgl_init(void)
{
    /* Initialize LVGL */
    const lvgl_port_cfg_t lvgl_cfg = ESP_LVGL_PORT_INIT_CONFIG();
    ESP_RETURN_ON_ERROR(lvgl_port_init(&lvgl_cfg), TAG, "LVGL port initialization failed");

    /* Add LCD screen */
    ESP_LOGD(TAG, "Add LCD screen");
    const lvgl_port_display_cfg_t disp_cfg = {
        .io_handle = io_handle,
        .panel_handle = lcd_panel,
        .buffer_size = EXAMPLE_LCD_H_RES * EXAMPLE_LCD_V_RES,
        .double_buffer = true,
        .hres = EXAMPLE_LCD_H_RES,
        .vres = EXAMPLE_LCD_V_RES,
        .monochrome = false,
        .color_format = LV_COLOR_FORMAT,
        .rotation = {
            .swap_xy = false,
            .mirror_x = false,
            .mirror_y = false,
        },
        .flags = {
            .buff_dma = false,
            .buff_spiram = true,
            .sw_rotate = true,
            .swap_bytes = false,
            .full_refresh = false,
            .direct_mode = false,
        }
    };

    const lvgl_port_display_dsi_cfg_t dpi_cfg = {
        .flags = {
            .avoid_tearing = false,
        }
    };

    lvgl_disp = lvgl_port_add_disp_dsi(&disp_cfg, &dpi_cfg);
    if (!lvgl_disp) {
        return ESP_FAIL;
    }

    /* Add touch input (如果触摸初始化失败，touch_handle 为 NULL，跳过即可，不影响显示) */
    if (touch_handle) {
        const lvgl_port_touch_cfg_t touch_cfg = {
            .disp = lvgl_disp,
            .handle = touch_handle,
        };
        lvgl_touch_indev = lvgl_port_add_touch(&touch_cfg);

        /*
         * esp_lvgl_port 因为 int_gpio_num 配置了中断脚，会自动把 indev 设成
         * LV_INDEV_MODE_EVENT（只在 GT1151 触发 INT 中断时才读一次坐标）。
         * 如果 GT1151 在连续按住/滑动过程中并不是每次坐标更新都稳定拉一次 INT
         * （不同固件配置差异很大），就会表现为“拖动识别不好”——数据更新太稀疏，
         * LVGL 只拿到零星几个点，连不成连续轨迹。
         * 这里强制改回 LV_INDEV_MODE_TIMER（轮询模式），并把轮询周期调快到 10ms，
         * 不管 GT1151 是否触发中断，都固定高频去 I2C 读一次最新坐标，拖动轨迹会连续很多。
         */
        if (lvgl_touch_indev) {
            lv_indev_set_mode(lvgl_touch_indev, LV_INDEV_MODE_TIMER);
            lv_timer_t *touch_read_timer = lv_indev_get_read_timer(lvgl_touch_indev);
            if (touch_read_timer) {
                lv_timer_set_period(touch_read_timer, 10);
            }

            /*
             * LVGL 判断"这是一次点击"还是"这是一次滑动/滚动"的依据是：
             * 每次读取坐标时，和上一次坐标的差值(vect)只要在某一帧超过 scroll_limit(默认 10px)，
             * 就会把这次按压标记为"发生了移动"(press_moved=1)，从而不会触发 LV_EVENT_CLICKED，
             * 而是进入滚动/拖动逻辑；哪怕后面手指其实没怎么动，只要中途有一帧跳变超过阈值就回不去了。
             * GT1151 这类电容屏在手指刚接触/刚离开的瞬间，触摸面积和压力都在变化，原始坐标容易有
             * 几像素到十几像素的抖动，10ms 高频轮询下这种抖动很容易偶尔超过默认的 10px 阈值，
             * 于是“快速点一下”有时被误判成“滑动”，造成点击和滑动分不清、行为不稳定。
             * 这里把 scroll_limit 适当调大（给抖动留出更多容差），点击判定会更稳定，
             * 真正的滑动手势（动辄几十上百像素的位移）完全不受影响。
             */
            lv_indev_set_scroll_limit(lvgl_touch_indev, 25);
        }
    }

    return ESP_OK;
}

/* ------------------------- 触摸测试 UI ------------------------- */
#define TOUCH_TEST_MAX_DOTS 128
static lv_obj_t *touch_dots[TOUCH_TEST_MAX_DOTS];
static int touch_dot_idx = 0;
static lv_obj_t *touch_info_label = NULL;
static uint32_t touch_count = 0;

static void touch_test_draw_dot(lv_coord_t x, lv_coord_t y)
{
    lv_obj_t *scr = lv_scr_act();
    lv_obj_t *dot = touch_dots[touch_dot_idx];
    if (!dot) {
        dot = lv_obj_create(scr);
        lv_obj_remove_style_all(dot);
        lv_obj_set_size(dot, 16, 16);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(dot, lv_palette_main(LV_PALETTE_RED), 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        lv_obj_clear_flag(dot, LV_OBJ_FLAG_CLICKABLE);
        touch_dots[touch_dot_idx] = dot;
    }
    lv_obj_set_pos(dot, x - 8, y - 8);
    lv_obj_move_foreground(dot);
    lv_obj_clear_flag(dot, LV_OBJ_FLAG_HIDDEN);
    touch_dot_idx = (touch_dot_idx + 1) % TOUCH_TEST_MAX_DOTS;
}

static void touch_test_event_cb(lv_event_t *e)
{
    lv_indev_t *indev = lv_event_get_indev(e);
    if (!indev) {
        return;
    }
    lv_point_t p;
    lv_indev_get_point(indev, &p);

    touch_test_draw_dot(p.x, p.y);
    touch_count++;

    if (touch_info_label) {
        lv_label_set_text_fmt(touch_info_label, "触摸 #%" PRIu32 "   X=%d  Y=%d",
                               touch_count, (int)p.x, (int)p.y);
    }
}

static void touch_test_clear_cb(lv_event_t *e)
{
    (void)e;
    for (int i = 0; i < TOUCH_TEST_MAX_DOTS; i++) {
        if (touch_dots[i]) {
            lv_obj_add_flag(touch_dots[i], LV_OBJ_FLAG_HIDDEN);
        }
    }
    touch_count = 0;
    if (touch_info_label) {
        lv_label_set_text(touch_info_label, "等待触摸...");
    }
}

static void app_touch_test_ui(void)
{
    lv_obj_t *scr = lv_scr_act();
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

    /* 整屏监听触摸事件，按下/滑动时都画点，用来验证触摸是否可用、坐标是否准确 */
    lv_obj_add_event_cb(scr, touch_test_event_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(scr, touch_test_event_cb, LV_EVENT_PRESSING, NULL);

    /* 四角 + 中心 校准标记：用来肉眼检查触摸坐标和显示坐标是否对齐（有没有 swap_xy / mirror 问题）*/
    const lv_point_t marks[] = {
        {10, 10},
        {EXAMPLE_LCD_H_RES - 10, 10},
        {10, EXAMPLE_LCD_V_RES - 10},
        {EXAMPLE_LCD_H_RES - 10, EXAMPLE_LCD_V_RES - 10},
        {EXAMPLE_LCD_H_RES / 2, EXAMPLE_LCD_V_RES / 2},
    };
    for (size_t i = 0; i < sizeof(marks) / sizeof(marks[0]); i++) {
        lv_obj_t *cross = lv_obj_create(scr);
        lv_obj_remove_style_all(cross);
        lv_obj_set_size(cross, 24, 24);
        lv_obj_set_style_border_width(cross, 2, 0);
        lv_obj_set_style_border_color(cross, lv_palette_main(LV_PALETTE_GREEN), 0);
        lv_obj_set_style_border_opa(cross, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(cross, LV_RADIUS_CIRCLE, 0);
        lv_obj_clear_flag(cross, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_pos(cross, marks[i].x - 12, marks[i].y - 12);
    }

    touch_info_label = lv_label_create(scr);
    lv_obj_set_style_text_color(touch_info_label, lv_color_white(), 0);
    lv_obj_set_style_text_font(touch_info_label, &lv_font_montserrat_24, 0);
    lv_label_set_text(touch_info_label, touch_handle ? "等待触摸..." : "触摸未初始化成功（仅测屏）");
    lv_obj_align(touch_info_label, LV_ALIGN_TOP_MID, 0, 20);

    lv_obj_t *clear_btn = lv_button_create(scr);
    lv_obj_set_size(clear_btn, 160, 56);
    lv_obj_align(clear_btn, LV_ALIGN_BOTTOM_MID, 0, -20);
    lv_obj_add_event_cb(clear_btn, touch_test_clear_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *clear_label = lv_label_create(clear_btn);
    lv_label_set_text(clear_label, "清除轨迹");
    lv_obj_center(clear_label);
}

void app_main(void)
{
    /* LCD HW initialization */
    ESP_ERROR_CHECK(app_lcd_init());

    /* Touch initialization（触摸失败不应阻塞屏幕显示，仅打印警告继续） */
    esp_err_t touch_ret = app_touch_init();
    if (touch_ret != ESP_OK) {
        ESP_LOGW(TAG, "Touch init failed (0x%x), continuing without touch", touch_ret);
    }

    /* LVGL initialization */
    ESP_ERROR_CHECK(app_lvgl_init());

    /* Show LVGL objects */
    lvgl_port_lock(0);

    lv_demo_widgets();

    lvgl_port_unlock();
}
