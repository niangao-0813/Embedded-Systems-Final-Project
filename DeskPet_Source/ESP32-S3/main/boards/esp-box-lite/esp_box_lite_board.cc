#include "application.h"
#include "assets/lang_config.h"
#include "button.h"
#include "codecs/es8311_audio_codec.h"
#include "display/oled_display.h"
#include "led/circular_strip.h"
#include "wifi_board.h"

#include <driver/i2c_master.h>
#include <driver/uart.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_vendor.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <atomic>
#include <string_view>

namespace {
constexpr uart_port_t game_uart = UART_NUM_1;
constexpr gpio_num_t game_rx = GPIO_NUM_2;
constexpr char tag[] = "GameVoice";

enum class Prize { None, Catch, Reaction, Snake };
std::atomic<Prize> pending_prize{Prize::None};
std::atomic<bool> playback_scheduled{false};

Prize PrizeFor(std::string_view message)
{
    if (message == "WIN CATCH") {
        return Prize::Catch;
    }
    if (message == "WIN PLAY") {
        return Prize::Reaction;
    }
    if (message == "WIN SNAKE") {
        return Prize::Snake;
    }
    return Prize::None;
}

std::string_view SoundForPrize(Prize prize)
{
    switch (prize) {
    case Prize::Catch:
        return Lang::Sounds::OGG_GAME_CATCH_WIN;
    case Prize::Reaction:
        return Lang::Sounds::OGG_GAME_PLAY_WIN;
    case Prize::Snake:
        return Lang::Sounds::OGG_GAME_SNAKE_WIN;
    case Prize::None:
        return {};
    }
    return {};
}

bool CanPlay(Application& app)
{
    auto state = app.GetDeviceState();
    return (state == kDeviceStateIdle || state == kDeviceStateWifiConfiguring) &&
           app.GetAudioService().IsIdle();
}
}

class EspBoxBoardLite : public WifiBoard {
public:
    EspBoxBoardLite()
    {
        InitDisplay();
        boot_button_.OnClick([this]() {
            auto& app = Application::GetInstance();
            if (app.GetDeviceState() == kDeviceStateStarting) {
                EnterWifiConfigMode();
            } else {
                app.ToggleChatState();
            }
        });
        InitGameReceiver();
    }

    AudioCodec* GetAudioCodec() override
    {
        static Es8311AudioCodec codec(
            bus_, I2C_NUM_1, 16000, 16000,
            GPIO_NUM_15, GPIO_NUM_16, GPIO_NUM_18, GPIO_NUM_8, GPIO_NUM_17,
            GPIO_NUM_7, ES8311_CODEC_DEFAULT_ADDR);
        return &codec;
    }

    Display* GetDisplay() override { return display_; }

    Led* GetLed() override
    {
        static CircularStrip led(GPIO_NUM_48, 1);
        return &led;
    }

private:
    i2c_master_bus_handle_t bus_ = nullptr;
    Display* display_ = nullptr;
    Button boot_button_{GPIO_NUM_0};

    void InitDisplay()
    {
        i2c_master_bus_config_t bus_config{};
        bus_config.i2c_port = I2C_NUM_1;
        bus_config.sda_io_num = GPIO_NUM_41;
        bus_config.scl_io_num = GPIO_NUM_42;
        bus_config.clk_source = I2C_CLK_SRC_DEFAULT;
        bus_config.glitch_ignore_cnt = 7;
        bus_config.flags.enable_internal_pullup = true;
        ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus_));

        esp_lcd_panel_io_i2c_config_t io_config{};
        io_config.dev_addr = 0x3c;
        io_config.scl_speed_hz = 400000;
        io_config.control_phase_bytes = 1;
        io_config.dc_bit_offset = 6;
        io_config.lcd_cmd_bits = 8;
        io_config.lcd_param_bits = 8;
        esp_lcd_panel_io_handle_t io = nullptr;
        ESP_ERROR_CHECK(esp_lcd_new_panel_io_i2c_v2(bus_, &io_config, &io));

        esp_lcd_panel_ssd1306_config_t size{};
        size.height = 32;
        esp_lcd_panel_dev_config_t panel_config{};
        panel_config.reset_gpio_num = -1;
        panel_config.bits_per_pixel = 1;
        panel_config.vendor_config = &size;
        esp_lcd_panel_handle_t panel = nullptr;
        ESP_ERROR_CHECK(esp_lcd_new_panel_ssd1306(io, &panel_config, &panel));
        ESP_ERROR_CHECK(esp_lcd_panel_reset(panel));
        ESP_ERROR_CHECK(esp_lcd_panel_init(panel));
        ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(panel, true));
        display_ = new OledDisplay(io, panel, 128, 32, true, true);
    }

    void InitGameReceiver()
    {
        uart_config_t config{};
        config.baud_rate = 115200;
        config.data_bits = UART_DATA_8_BITS;
        config.parity = UART_PARITY_DISABLE;
        config.stop_bits = UART_STOP_BITS_1;
        config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
        config.source_clk = UART_SCLK_DEFAULT;
        if (uart_param_config(game_uart, &config) != ESP_OK ||
            uart_set_pin(game_uart, UART_PIN_NO_CHANGE, game_rx,
                         UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) != ESP_OK ||
            uart_driver_install(game_uart, 256, 0, 0, nullptr, 0) != ESP_OK) {
            ESP_LOGE(tag, "Game serial unavailable");
            return;
        }
        gpio_pullup_en(game_rx);
        if (xTaskCreate(GameReceiver, "game_voice", 3072, nullptr, 4, nullptr) != pdPASS) {
            uart_driver_delete(game_uart);
            ESP_LOGE(tag, "Cannot start game receiver");
        }
    }

    static void GameReceiver(void*)
    {
        auto& app = Application::GetInstance();
        char line[16];
        size_t length = 0;
        bool discard = false;
        for (;;) {
            uint8_t bytes[32];
            int count = uart_read_bytes(game_uart, bytes, sizeof(bytes), pdMS_TO_TICKS(100));
            for (int i = 0; i < count; ++i) {
                if (bytes[i] == '\n') {
                    if (!discard) {
                        const auto prize = PrizeFor({line, length});
                        if (prize != Prize::None) {
                            pending_prize.store(prize);
                        }
                    }
                    length = 0;
                    discard = false;
                } else if (length < sizeof(line)) {
                    line[length++] = static_cast<char>(bytes[i]);
                } else {
                    discard = true;
                }
            }
            if (pending_prize.load() != Prize::None && CanPlay(app) &&
                !playback_scheduled.exchange(true)) {
                app.Schedule([]() {
                    auto& application = Application::GetInstance();
                    if (CanPlay(application)) {
                        const auto sound = SoundForPrize(pending_prize.exchange(Prize::None));
                        if (!sound.empty()) {
                            Board::GetInstance().GetDisplay()->ShowNotification("WIN!");
                            application.PlaySound(sound);
                            ESP_LOGI(tag, "Played game encouragement");
                        }
                    }
                    playback_scheduled.store(false);
                });
            }
        }
    }
};

DECLARE_BOARD(EspBoxBoardLite);
