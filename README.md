# Лабораторна робота №7 — Відтворення мелодії через CS43L22 DAC (I2C + I2S)

**Дисципліна:** Архітектура комп'ютерів 3  
**Студент:** Сас Євгеній Олександрович, ІО-31  
**Викладач:** Каплунов Артем Володимирович  

## Тема
Відтворення мелодії через аудіо DAC CS43L22 за допомогою I2C та I2S інтерфейсів STM32F4-Discovery

## Апаратне забезпечення
| Інтерфейс | Піни | Призначення |
|-----------|------|-------------|
| I2C1 SCL | PB6 (AF4) | Керування CS43L22 |
| I2C1 SDA | PB9 (AF4) | Керування CS43L22 |
| I2S3 WS | PA4 (AF6) | Word Select (LRCK) |
| I2S3 MCK | PC7 (AF6) | Master Clock → CS43L22 |
| I2S3 CK | PC10 (AF6) | Bit Clock |
| I2S3 SD | PC12 (AF6) | Serial Data |
| RESET | PD4 | CS43L22 Hardware Reset |
| CS43L22 I2C addr | 0x94 | 7-bit: 0x4A |

## Ключові параметри
| Параметр | Значення |
|----------|----------|
| PLLI2SN | 88 |
| PLLI2SR | 4 |
| I2S частота | 8 kHz |
| DMA режим | Circular (безперервний MCLK) |
| Мелодія | Twinkle Twinkle Little Star × 3 |
| BEAT | 280 мс |

## Файли
| Файл | Опис |
|------|------|
| `main.c` | CS43L22 init, Beep Generator, мелодія + LED sync |
| `lab7_i2c.sal` | Трейс I2C транзакцій (Logic 2) |

## Відеозапис
[Переглянути відео виконання](https://drive.google.com/file/d/17uu2GWxovaVPaG7krTaC-lVwNNni6Re2/view?usp=sharing)
