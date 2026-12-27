// TFTstream コア最小スケッチ (Nano + モックドライバ)
// TFT ハードウェアの無いボードでも、差分描画コアとフォーマットが
// 実コアでコンパイルできることの確認用 (検証層②)。
// 実描画はしない (ドライバは呼び出しを数えるだけ)。
//
// ビルド例 (リポジトリルートから):
//   arduino-cli compile --fqbn arduino:avr:nano --library .
//     examples/TftCoreMockNano
#include "TFTstream.h"
#include "TFTstreamBar.h"

// モックドライバ: 240x320、固定幅 6px/文字、行高 8px 想定。
struct MockDriver {
    uint32_t fill_calls;
    uint32_t text_calls;
    MockDriver() : fill_calls(0), text_calls(0) {}
    bool begin() { return true; }
    int16_t width() const { return 240; }
    int16_t height() const { return 320; }
    void fill_rect(int16_t, int16_t, int16_t, int16_t, uint16_t) {
        ++fill_calls;
    }
    void draw_text(int16_t, int16_t, const char *, uint16_t,
                   uint16_t) {
        ++text_calls;
    }
    int16_t text_width(const char *text) {
        int16_t n = 0;
        while (text[n] != '\0') ++n;
        return static_cast<int16_t>(n * 6);
    }
    int16_t line_height() { return 8; }
};

static MockDriver drv;
static tftstream::Display<MockDriver, 2, 16> screen(drv);
static uint32_t last_ms = 0;
static int16_t counter = 0;

void setup() {
    Serial.begin(115200);
    screen.begin(tftstream::color::Black);
    screen.cursor(0, 0) << tftstream::fg(tftstream::color::White)
                        << "TFTstream mock";
    Serial.println("begin (mock driver)");
}

void loop() {
    const uint32_t now = millis();
    if (now - last_ms >= 1000) {
        last_ms = now;
        // 差分フィールド: 値が変わるので毎回再描画される。
        // 同値のときはドライバが呼ばれない (text_calls 不変)。
        screen.field(0, 0, 16) << "count=" << counter;
        screen.field(1, 0, 24) << "fixed="
                               << tftstream::fixed(counter * 5, 1);
        tftstream::draw_bar(screen, 0, 40, 100, 10,
                            counter % 101, tftstream::color::Green,
                            tftstream::color::Gray);
        ++counter;
        Serial.print("text_calls=");
        Serial.print(drv.text_calls);
        Serial.print(" fill_calls=");
        Serial.println(drv.fill_calls);
    }
    if (!screen) {
        Serial.print("stream fail, error=");
        Serial.println(static_cast<int>(screen.last_error()));
        screen.clear();
    }
}
