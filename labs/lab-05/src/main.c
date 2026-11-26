/*
 * ПМК. Практика 5 — таймер TIM1 и счётчик на SSD1306.
 * Старинская Светлана Романовна.
 * Основа и изменения описаны в README.md.
 */
#include <stdint.h>
#include "stm32f10x.h"

// пины для дисплея (порт А)
#define PIN_DC 1U    // PA1
#define PIN_RES 2U   // PA2
#define PIN_CS 4U    // PA4
#define PIN_SCK 5U   // PA5 (CLK)
#define PIN_MOSI 7U  // PA7 (DIN)

void sys_delay(uint32_t ticks) {
    for (volatile uint32_t i = 0; i < ticks; i++);
}

// инициализация SPI1 и нужных ножек
void SPI1_Init(void) {
    // тактирование порта А, альтернативных функций и самого SPI1
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN | RCC_APB2ENR_AFIOEN | RCC_APB2ENR_SPI1EN;

    // сбрасываем биты для PA1, PA2, PA4, PA5, PA7
    GPIOA->CRL &= ~(0xF0FF0FF0U);

    // PA1, PA2, PA4 на обычный выход push-pull (0x3)
    GPIOA->CRL |= (0x3U << 4) | (0x3U << 8) | (0x3U << 16);

    // PA5 и PA7 как альтернативная функция push-pull для SPI (0xB)
    GPIOA->CRL |= (0xBU << 20) | (0xBU << 28);

    // по дефолту CS=1 и RES=1
    GPIOA->ODR |= (1U << PIN_CS) | (1U << PIN_RES);

    // настройка SPI1: мастер, делитель 256, программный CS и включаем модуль
    SPI1->CR1 = SPI_CR1_CPOL | SPI_CR1_CPHA | SPI_CR1_MSTR | 
                SPI_CR1_BR | SPI_CR1_SSM | SPI_CR1_SSI | SPI_CR1_SPE;
}

void SPI1_Write(uint8_t data) {
    // ждем пока буфер передатчика освободится
    while (!(SPI1->SR & SPI_SR_TXE));
    
    SPI1->DR = data;

    // В полном дуплексе каждый переданный байт сопровождается приёмом.
    // MISO дисплея не подключён, но регистр нужно читать, чтобы не было OVR.
    while (!(SPI1->SR & SPI_SR_RXNE));
    (void)SPI1->DR;
    
    // ждем конца передачи, чтобы не дернуть CS раньше времени
    while (SPI1->SR & SPI_SR_BSY);
}

// чтение байта (для задания, сам экран ничего не возвращает)
uint8_t SPI1_Read(void) {
    while (!(SPI1->SR & SPI_SR_TXE));
    SPI1->DR = 0; // запускаем обмен
    while (!(SPI1->SR & SPI_SR_RXNE));
    uint8_t data = (uint8_t)SPI1->DR;
    while (SPI1->SR & SPI_SR_BSY);
    return data;
}

// отправка команды (DC = 0)
void oled_send_cmd(uint8_t cmd) {
    GPIOA->ODR &= ~(1U << PIN_CS); // CS в 0
    GPIOA->ODR &= ~(1U << PIN_DC); // DC в 0 (команда)
    sys_delay(100);
    SPI1_Write(cmd);
    GPIOA->ODR |= (1U << PIN_CS); // CS обратно в 1
}

// отправка данных (DC = 1)
void oled_send_data(uint8_t data) {
    GPIOA->ODR &= ~(1U << PIN_CS); // CS = 0
    GPIOA->ODR |= (1U << PIN_DC);  // DC = 1 (данные)
    sys_delay(100);
    SPI1_Write(data);
    GPIOA->ODR |= (1U << PIN_CS);  // CS = 1
}

// начальная настройка экрана
void oled_setup(void) {
    // перезагрузка экрана через RES
    GPIOA->ODR &= ~(1U << PIN_RES);
    sys_delay(50000);
    GPIOA->ODR |= (1U << PIN_RES);
    sys_delay(50000);

    oled_send_cmd(0xAE); // выключаем экран перед настройкой

    // Явно задаём геометрию панели 128x64 и расположение строк.
    oled_send_cmd(0xA8); // multiplex ratio
    oled_send_cmd(0x3F); // 64 строки
    oled_send_cmd(0xD3); // смещение изображения
    oled_send_cmd(0x00);
    oled_send_cmd(0x40); // первая строка изображения
    oled_send_cmd(0xDA); // конфигурация COM для панели 128x64
    oled_send_cmd(0x12);
    oled_send_cmd(0xA4); // отображать содержимое RAM
    oled_send_cmd(0xA6); // обычное изображение без инверсии

    // горизонтальный режим адресации
    oled_send_cmd(0x20);
    oled_send_cmd(0x00);

    // включаем питание (charge pump)
    oled_send_cmd(0x8D);
    oled_send_cmd(0x14);

    // Экран включается после записи всего кадра в main().
}

// Шрифт 5x7: один байт задаёт вертикальный столбец, младший бит — сверху.
static const uint8_t digit_font[10][5] = {
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, // 0
    {0x00, 0x42, 0x7F, 0x40, 0x00}, // 1
    {0x42, 0x61, 0x51, 0x49, 0x46}, // 2
    {0x21, 0x41, 0x45, 0x4B, 0x31}, // 3
    {0x18, 0x14, 0x12, 0x7F, 0x10}, // 4
    {0x27, 0x45, 0x45, 0x45, 0x39}, // 5
    {0x3C, 0x4A, 0x49, 0x49, 0x30}, // 6
    {0x01, 0x71, 0x09, 0x05, 0x03}, // 7
    {0x36, 0x49, 0x49, 0x49, 0x36}, // 8
    {0x06, 0x49, 0x49, 0x29, 0x1E}  // 9
};

static uint8_t screen_buffer[128U * 64U / 8U];
static volatile uint8_t current_digit = 0;

// Рисуем одну крупную цифру 30x42 по центру дисплея 128x64.
static void oled_draw_digit(uint8_t digit) {
    for (uint32_t i = 0; i < sizeof(screen_buffer); i++) {
        screen_buffer[i] = 0;
    }

    for (uint8_t col = 0; col < 5; col++) {
        for (uint8_t row = 0; row < 7; row++) {
            if (digit_font[digit][col] & (1U << row)) {
                for (uint8_t dy = 0; dy < 6; dy++) {
                    uint8_t y = 11U + row * 6U + dy;
                    for (uint8_t dx = 0; dx < 6; dx++) {
                        uint8_t x = 49U + col * 6U + dx;
                        screen_buffer[(y / 8U) * 128U + x] |= (uint8_t)(1U << (y % 8U));
                    }
                }
            }
        }
    }

    // Полная перезапись кадра удаляет остатки предыдущей цифры.
    oled_send_cmd(0x21);
    oled_send_cmd(0x00);
    oled_send_cmd(0x7F);
    oled_send_cmd(0x22);
    oled_send_cmd(0x00);
    oled_send_cmd(0x07);
    for (uint32_t i = 0; i < sizeof(screen_buffer); i++) {
        oled_send_data(screen_buffer[i]);
    }
}

void TIM1_Init(void) {
    // SystemInit из startup настраивает PLL; здесь читаем фактические делители.
    // При отказе HSE SystemCoreClockUpdate учитывает оставшийся источник HSI.
    SystemCoreClockUpdate();
    uint32_t timer_clock = SystemCoreClock;
    uint32_t apb2_prescaler = (RCC->CFGR & RCC_CFGR_PPRE2) >> 11;
    if (apb2_prescaler >= 4U) {
        timer_clock >>= (apb2_prescaler - 3U); // PCLK2 = HCLK / APB2 divider
        timer_clock *= 2U; // у таймера частота удваивается, если APB2 divider > 1
    }

    RCC->APB2ENR |= RCC_APB2ENR_TIM1EN;
    RCC->APB2RSTR |= RCC_APB2RSTR_TIM1RST;
    RCC->APB2RSTR &= ~RCC_APB2RSTR_TIM1RST;

    // Тик счётчика — 10 кГц. (PSC+1)*(ARR+1)/f_TIM1 = 1 секунда.
    // При 72 МГц PSC=7199 и ARR=9999, оба значения помещаются в 16 бит.
    TIM1->CR1 = TIM_CR1_ARPE;
    TIM1->PSC = timer_clock / 10000U - 1U;
    TIM1->ARR = 10000U - 1U;
    TIM1->CNT = 0;
    TIM1->EGR = TIM_EGR_UG; // применяем предделитель и перезагружаем счётчик
    TIM1->SR = 0; // UG мог установить UIF: первая смена цифры нужна через 1 с

    NVIC_ClearPendingIRQ(TIM1_UP_IRQn);
    NVIC_SetPriority(TIM1_UP_IRQn, 2U);
    NVIC_EnableIRQ(TIM1_UP_IRQn);
    TIM1->DIER = TIM_DIER_UIE;
    TIM1->CR1 |= TIM_CR1_CEN;
}

// Имя совпадает с обработчиком Update TIM1 в таблице векторов STM32F103.
void TIM1_UP_IRQHandler(void) {
    if (TIM1->SR & TIM_SR_UIF) {
        // Запись 0 очищает UIF; единицы сохраняют остальные флаги SR.
        TIM1->SR = (uint16_t)~TIM_SR_UIF;
        current_digit = (uint8_t)((current_digit + 1U) % 10U);
        oled_draw_digit(current_digit);
    }
}

int main(void) {
    SPI1_Init();
    oled_setup();
    oled_draw_digit(0);
    oled_send_cmd(0xAF); // включаем дисплей после записи изображения
    TIM1_Init();

    while (1) {
        __WFI(); // следующую цифру выводит прерывание, задержки в main не нужны
    }
}
