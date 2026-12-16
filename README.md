# ESP32 power monitor

Плата ESP32 з дисплеєм 240×240 у коробці. Вона:

- читає інвертор Deye SUN-6K-SG05LP1 через Solarman-логер;
- показує стан мережі, SOC, навантаження і бойлер;
- автоматично керує бойлером 1,5 кВт через Tuya-розетку;
- дає сигнал на вимкнення / пробудження домашнього сервера;
- шле сповіщення в Telegram.

Усе працює локально, без хмари й без сервера.

| Документ | Про що |
|---|---|
| [DESIGN.md](DESIGN.md) | вимоги, правила бойлера, сповіщення (затверджено користувачем) |
| [DECISIONS.md](DECISIONS.md) | журнал рішень і того, що знайшлося під час розробки |
| [SOLDERING.md](SOLDERING.md) | розводка й пайка плати як її реально зібрано |
| [CLAUDE.md](CLAUDE.md) | правила для AI-агентів, які працюють з цим кодом |

## Мережа й залізо

| Що | Адреса / пін |
|---|---|
| Плата (ESP32-D0WD-V3, 4 МБ) | `192.168.50.108` |
| Solarman-логер Deye (SN у `secrets.yaml`) | `192.168.50.201:8899` |
| Розетка бойлера Tuya T34, протокол 3.5 | `192.168.50.113:6668` |
| Сервер для Wake-on-LAN | MAC у `secrets.yaml` |
| Дисплей ST7789 | SCK GPIO18, SDA GPIO23, RES GPIO4, DC GPIO16, BLK GPIO22 |
| Кнопки «Дисплей» / «Сервер» / «Бойлер» | GPIO32 / GPIO33 / GPIO25 (на GND) |

Живлення v1: USB-C гніздо на корпусі (VIN/GND) від зарядника на резервній лінії Deye. **Не підключати USB-C і micro-USB ESP32 одночасно.**

## Файли

| Файл | Що робить |
|---|---|
| `power-monitor.yaml` | конфіг ESPHome: опитування, екран, кнопки, бойлер, Telegram |
| `settings.yaml` | межі й затримка бойлера; після зміни — перезалити |
| `solarman_v5.h` | клієнт Solarman V5 (Modbus через логер) |
| `tuya_v35.h` | локальний протокол Tuya 3.5 (AES-GCM, узгодження сесійного ключа) |
| `boiler_gate.h` | правила дозволу бойлера, без мережевого коду |
| `test_*.cpp` | хост-тести на assert |
| `tools/tuya_cli.cpp` | керування розеткою з Mac тим самим кодом, що й у прошивці |
| `tools/fake_tuya_plug.py` | імітація розетки 3.5 на `127.0.0.1:6668` |
| `tools/gen_tuya_vectors.py` | генерує тестові вектори з tinytuya |
| `secrets.yaml` | Wi-Fi, паролі, `tuya_key`, токен Telegram, SN логера, MAC сервера. **Не в git.** |

## Підготовка (один раз)

```bash
python3 -m venv .venv && .venv/bin/pip install -r requirements.txt
```

```bash
brew install mbedtls@3
```

У `secrets.yaml` потрібні: `wifi_ssid`, `wifi_password`, `ota_password`, `web_password`, `tuya_key` (16 символів, з `tinytuya wizard`), `telegram_token`, `telegram_chat_id`, `solarman_logger_sn` (з наліпки логера, в лапках), `server_mac` (сервер для Wake-on-LAN, в лапках), `api_key` (`openssl rand -base64 32`, ним же підключається Home Assistant).

## Тести на Mac

```bash
c++ -std=c++17 -Wall test_boiler_gate.cpp -o /tmp/tb && /tmp/tb
```

```bash
c++ -std=c++17 test_solarman.cpp -o /tmp/t && /tmp/t
```

```bash
P=$(brew --prefix mbedtls@3); c++ -std=c++17 -I$P/include test_tuya_v35.cpp -L$P/lib -lmbedcrypto -o /tmp/tt && /tmp/tt
```

Кожен друкує `ok`.

## Збірка й заливка

По Wi-Fi (звичайний шлях):

```bash
.venv/bin/esphome run power-monitor.yaml --device 192.168.50.108 --no-logs
```

По кабелю (micro-USB, USB-C від'єднаний), якщо плата не стартує:

```bash
.venv/bin/esphome run power-monitor.yaml --device /dev/cu.usbserial-0001 --no-logs
```

Лог: вебсторінка `http://192.168.50.108` (логін `power`, пароль `web_password`). `esphome logs` по мережі теж працює через `api:` (ключ `api_key`). Повний лог від старту можна читати лише по кабелю. Розшифрувати crash backtrace:

```bash
~/Library/Caches/esphome/idf/tools/xtensa-esp-elf/*/xtensa-esp-elf/bin/xtensa-esp32-elf-addr2line -pfiaC -e .esphome/build/power-monitor/build/firmware.elf <адреси>
```

## Розетка з Mac

```bash
P=$(brew --prefix mbedtls@3); c++ -std=c++17 -I$P/include -I. tools/tuya_cli.cpp -L$P/lib -lmbedcrypto -o /tmp/tuya_cli
```

```bash
/tmp/tuya_cli 192.168.50.113 status
```

Команди: `status`, `on`, `off`, `countdown <s>`. Ключ береться з `secrets.yaml`. Щоб перевірити роботу без справжньої розетки: запусти `.venv/bin/python -I tools/fake_tuya_plug.py` і використовуй `SECRETS=<файл з tuya_key: "0123456789abcdef">` та IP `127.0.0.1`.

## Підводні камені

Деталі й причини в [DECISIONS.md](DECISIONS.md).

- **Мережевий код до старту Wi-Fi роняє плату** (assert у lwIP). Будь-який скрипт із сокетами починається з `if (!network::is_connected()) return;`. Шаблонні перемикачі зі скриптами мають `restore_mode: DISABLED`.
- **Невдала OTA непомітна.** Якщо нова прошивка падає при старті, плата відкочується на попередню, а OTA вважається «успішною». Після заливки перевір дату збірки в лозі (`compiled on ...`).
- **Логи з `.h`-файлів пиши через `esph_log_w`, а не `ESP_LOGW`.** Заголовки ESP-IDF перевизначають `ESP_LOGW`, і такі рядки йдуть лише в UART, не у вебсторінку.
- **ESPHome оголошує `globals:` до `includes:`**, тому власні структури (`BoilerGate`) тримай як `static` у лямбді, а не як global.
- **Tuya T34:**
  - у відповіді на узгодження ключа перед nonce і HMAC стоїть 4-байтовий retcode;
  - потужність передається в DPS 22 (W × 0,1), таймер у DPS 9;
  - таймер слати окремою командою, бо разом із DPS 1 розетка скидає його в 0;
  - після ввімкнення розетка кілька секунд показує 0 W.
- **Хост-тести лінкуються з `mbedtls@3`**: у 4.x немає `gcm.h`, а ESP-IDF 5.5 має 3.6.
