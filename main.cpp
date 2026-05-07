/*
 * ============================================================================
 * ПРОГРАММА: ESP32 BLE ДЕМО
 * ============================================================================
 * 
 * Что делает эта программа:
 * 1. Создаёт Bluetooth Low Energy (BLE) сервер на ESP32
 * 2. Отображает информацию на OLED дисплее (128x64, SSD1306)
 * 3. Читает нажатия двух кнопок (на пинах D4 и D16)
 * 4. Управляет встроенным светодиодом (на пине GPIO2)
 * 5. Обменивается данными с компьютером или телефоном через BLE
 * 
 * Как это работает:
 * - ESP32 становится BLE устройством с именем "ESP32_Demo_Device"
 * - Устройство имеет один "сервис" и одну "характеристику"
 * - Характеристика - это "почтовый ящик" для обмена данными
 * - Клиент (браузер) подключается, читает/пишет в характеристику
 * - При нажатии кнопок ESP32 отправляет уведомления клиенту
 * 
 * Подключение пинов:
 * - D16 (GPIO16) -> кнопка UP (другой конец на GND)
 * - D4  (GPIO4)  -> кнопка DOWN (другой конец на GND)
 * - D21 (GPIO21) -> SDA (OLED дисплей)
 * - D22 (GPIO22) -> SCL (OLED дисплей)
 * - D2  (GPIO2)  -> встроенный LED (активный LOW)
 * 
 * Автор: Ваш проект
 * Дата: 2025
 * ============================================================================
 */

// Подключаем необходимые библиотеки
#include <Arduino.h>          // Основная библиотека Arduino
#include <BLEDevice.h>        // BLE библиотека
#include <BLEServer.h>        // BLE сервер
#include <BLEUtils.h>         // Вспомогательные BLE функции
#include <BLE2902.h>          // Нужен для уведомлений (notifications)
#include <Wire.h>             // I2C протокол для OLED дисплея
#include <Adafruit_GFX.h>     // Графическая библиотека для дисплеев
#include <Adafruit_SSD1306.h> // Драйвер для OLED SSD1306

// ============================================================================
// НАСТРОЙКИ ПИНОВ (константы)
// ============================================================================
#define BTN_UP       16    // Кнопка "+1" на пине D16 (GPIO16)
#define BTN_DOWN     4     // Кнопка "-1" на пине D4 (GPIO4)
#define LED_BUILTIN  2     // Встроенный LED на ESP32 (GPIO2)
#define OLED_SDA     21    // I2C данные для OLED (GPIO21)
#define OLED_SCL     22    // I2C тактовый сигнал для OLED (GPIO22)

// ============================================================================
// НАСТРОЙКИ OLED ДИСПЛЕЯ
// ============================================================================
#define SCREEN_WIDTH  128   // Ширина дисплея в пикселях
#define SCREEN_HEIGHT 64    // Высота дисплея в пикселях
#define OLED_RESET    -1    // Пин сброса не используется (-1 = не подключён)

// Создаём объект display для управления OLED
// Параметры: ширина, высота, ссылка на I2C объект, пин сброса
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// ============================================================================
// НАСТРОЙКИ BLE
// ============================================================================
// UUID (Universally Unique Identifier) - уникальные идентификаторы для BLE
// Это специальные строки, которые идентифицируют наш сервис и характеристику
// Клиент (браузер) должен знать эти UUID чтобы подключиться
#define SERVICE_UUID        "4fafc201-1fb5-459e-8fcc-c5c9c331914b"
#define CHARACTERISTIC_UUID "beb5483e-36e1-4688-b7f5-ea07361b26a8"

// Указатель на BLE характеристику (через неё будем отправлять/принимать данные)
BLECharacteristic *pCharacteristic;

// Глобальные переменные для состояния системы
bool deviceConnected = false;  // Подключён ли сейчас клиент?
int counter = 0;               // Счётчик (увеличивается/уменьшается кнопками)
bool ledState = false;         // Состояние LED (true = ВКЛ, false = ВЫКЛ)

// ============================================================================
// ПРОТОТИПЫ ФУНКЦИЙ (объявляем их заранее, чтобы компилятор знал о них)
// ============================================================================
void initOLED();                           // Инициализация дисплея
void updateOLED(String status, int value); // Обновление информации на дисплее
void updateOLEDButton(String button, int count); // Показать нажатие кнопки
void updateOLEDMessage(String message);    // Показать временное сообщение
void setupBLE();                           // Настройка BLE сервера
void sendDataToClient(String data);        // Отправка данных клиенту
void setupButtons();                       // Настройка пинов кнопок
void checkButtons();                       // Проверка нажатий кнопок
void setLED(bool on);                      // Управление LED (on = true/false)
void handleLEDCommand(bool on);            // Обработка команды LED

// ============================================================================
// КЛАСС ДЛЯ ОБРАБОТКИ ВХОДЯЩИХ КОМАНД ОТ КЛИЕНТА
// ============================================================================
/*
 * Этот класс срабатывает каждый раз, когда клиент (браузер) 
 * что-то записывает в нашу характеристику.
 * 
 * Аналогия: это как "почтальон", который приносит письма от клиента
 */
class MyCharacteristicCallbacks: public BLECharacteristicCallbacks {
    // Эта функция вызывается автоматически при записи данных от клиента
    void onWrite(BLECharacteristic *pCharacteristic) {
        // Получаем строку, которую прислал клиент
        String value = pCharacteristic->getValue().c_str();
        Serial.print("Received command: ");
        Serial.println(value);
        
        // Анализируем команду и выполняем нужное действие
        if (value == "LED_ON") {
            handleLEDCommand(true);      // Включаем LED
            sendDataToClient("LED_ON_OK");  // Подтверждаем клиенту
        } 
        else if (value == "LED_OFF") {
            handleLEDCommand(false);     // Выключаем LED
            sendDataToClient("LED_OFF_OK"); // Подтверждаем клиенту
        }
    }
};

// ============================================================================
// КЛАСС ДЛЯ ОБРАБОТКИ ПОДКЛЮЧЕНИЙ/ОТКЛЮЧЕНИЙ КЛИЕНТОВ
// ============================================================================
/*
 * Этот класс следит за тем, когда клиент подключается или отключается
 * 
 * Аналогия: это "швейцар", который открывает дверь когда приходит гость
 * и закрывает когда гость уходит
 */
class MyServerCallbacks: public BLEServerCallbacks {
    // Вызывается когда клиент ПОДКЛЮЧАЕТСЯ
    void onConnect(BLEServer* pServer) {
        deviceConnected = true;
        updateOLED("CONNECTED", counter);  // Показываем на дисплее
        Serial.println("Client connected!");
    }
    
    // Вызывается когда клиент ОТКЛЮЧАЕТСЯ
    void onDisconnect(BLEServer* pServer) {
        deviceConnected = false;
        updateOLED("DISCONNECTED", counter);  // Показываем на дисплее
        Serial.println("Client disconnected!");
        
        // Перезапускаем рекламу, чтобы устройство снова было видно
        // Без этого другие клиенты не смогут подключиться
        BLEDevice::startAdvertising();
    }
};

// ============================================================================
// ФУНКЦИИ УПРАВЛЕНИЯ OLED ДИСПЛЕЕМ
// ============================================================================

/*
 * Инициализация OLED дисплея
 * Проверяет подключение и показывает загрузочный экран
 */
void initOLED() {
    // Запускаем I2C шину на указанных пинах
    Wire.begin(OLED_SDA, OLED_SCL);
    
    // Пробуем подключиться к дисплею по адресу 0x3C (самый распространённый)
    if(!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
        Serial.println("SSD1306 address 0x3C failed");
        // Если не получилось, пробуем адрес 0x3D (второй вариант)
        if(!display.begin(SSD1306_SWITCHCAPVCC, 0x3D)) {
            Serial.println("SSD1306 address 0x3D failed");
            Serial.println("Check wiring!");
            for(;;);  // Останавливаем программу (бесконечный цикл)
        }
    }
    
    // Очищаем дисплей и показываем загрузочное сообщение
    display.clearDisplay();
    display.setTextSize(2);                    // Размер шрифта 2
    display.setTextColor(SSD1306_WHITE);       // Белый цвет
    display.setCursor(15, 20);                 // Позиция x=15, y=20
    display.println("ESP32");                  // Текст
    display.setCursor(10, 40);
    display.setTextSize(1);
    display.println("BOOTING...");
    display.display();                         // Отображаем на экране
    delay(2000);                               // Ждём 2 секунды
}

/*
 * Основной экран дисплея
 * Показывает статус подключения, счётчик и состояние LED
 */
void updateOLED(String status, int value) {
    display.clearDisplay();                    // Очищаем экран
    display.setTextSize(1);
    display.setCursor(0, 0);
    
    // Строка 1: Заголовок
    display.println("=== ESP32 BLE ===");
    
    // Строка 2: Статус подключения
    display.print("Status: ");
    display.println(status);
    
    // Строка 3: Счётчик
    display.print("Counter: ");
    display.println(value);
    
    // Строка 4: Состояние LED (исправлено!)
    display.print("LED: ");
    if (ledState) {
        display.println("ON ");
    } else {
        display.println("OFF");
    }
    
    // Строки 5-6: Подсказки по кнопкам
    display.println("");
    display.println("BTN16: +1");
    display.println("BTN4:  -1");
    
    display.display();                         // Обновляем экран
}

/*
 * Временный экран при нажатии кнопки
 * Показывается 0.5 секунды, затем возвращается к основному
 */
void updateOLEDButton(String button, int count) {
    display.clearDisplay();
    display.setTextSize(1);
    display.setCursor(0, 0);
    display.println("=== BUTTON PRESS ===");
    display.print("Button: ");
    display.println(button);
    display.print("Count: ");
    display.println(count);
    display.print("LED: ");
    display.println(ledState ? "ON " : "OFF");
    display.display();
    delay(500);  // Показываем полсекунды
    
    // Возвращаемся к основному экрану
    updateOLED(deviceConnected ? "CONNECTED" : "DISCONNECTED", counter);
}

/*
 * Показывает временное сообщение (например, "LED: ON")
 * Используется для обратной связи при командах
 */
void updateOLEDMessage(String message) {
    display.clearDisplay();
    display.setTextSize(1);
    display.setCursor(0, 0);
    display.println("=== COMMAND ===");
    display.println(message);
    display.display();
    delay(500);
    
    // Возвращаемся к основному экрану
    updateOLED(deviceConnected ? "CONNECTED" : "DISCONNECTED", counter);
}

// ============================================================================
// ФУНКЦИИ УПРАВЛЕНИЯ LED
// ============================================================================

/*
 * Управление встроенным светодиодом
 * ВНИМАНИЕ! На ESP32 встроенный LED имеет инверсную логику:
 * - LOW  (0) = LED ВКЛЮЧЁН
 * - HIGH (1) = LED ВЫКЛЮЧЁН
 * 
 * Поэтому при on=true мы подаём LOW, а при on=false - HIGH
 */
void setLED(bool on) {
    ledState = on;  // Сохраняем состояние
    
    if (on) {
        digitalWrite(LED_BUILTIN, HIGH);   // HIGH = LED горит
        Serial.println("LED turned ON");
        updateOLEDMessage("LED: ON");
    } else {
        digitalWrite(LED_BUILTIN, LOW);  // LOW = LED не горит
        Serial.println("LED turned OFF");
        updateOLEDMessage("LED: OFF");
    }
}

/*
 * Обработка команды управления LED
 * Обновляет LED и перерисовывает экран
 */
void handleLEDCommand(bool on) {
    setLED(on);
    updateOLED(deviceConnected ? "CONNECTED" : "DISCONNECTED", counter);
}

// ============================================================================
// ФУНКЦИИ НАСТРОЙКИ BLE
// ============================================================================

/*
 * Настройка BLE сервера
 * Создаёт Bluetooth устройство, сервис и характеристику
 * Начинает рекламу (делает устройство видимым)
 */
void setupBLE() {
    // 1. Инициализируем BLE с именем устройства (будет видно в списке Bluetooth)
    BLEDevice::init("ESP32_Demo_Device");
    
    // 2. Создаём BLE сервер (точку доступа)
    BLEServer *pServer = BLEDevice::createServer();
    pServer->setCallbacks(new MyServerCallbacks());  // Устанавливаем обработчик подключений
    
    // 3. Создаём сервис (контейнер для характеристик)
    BLEService *pService = pServer->createService(SERVICE_UUID);
    
    // 4. Создаём характеристику (почтовый ящик для данных)
    //    Свойства:
    //    - READ: клиент может читать
    //    - WRITE: клиент может писать
    //    - NOTIFY: ESP32 может отправлять уведомления клиенту
    pCharacteristic = pService->createCharacteristic(
        CHARACTERISTIC_UUID,
        BLECharacteristic::PROPERTY_READ |
        BLECharacteristic::PROPERTY_WRITE |
        BLECharacteristic::PROPERTY_NOTIFY
    );
    
    // 5. Устанавливаем обработчик входящих команд (важно!)
    pCharacteristic->setCallbacks(new MyCharacteristicCallbacks());
    
    // 6. Добавляем дескриптор (нужен для работы уведомлений)
    pCharacteristic->addDescriptor(new BLE2902());
    
    // 7. Запускаем сервис
    pService->start();
    
    // 8. Настраиваем рекламу (чтобы устройство было видно другим)
    BLEAdvertising *pAdvertising = BLEDevice::getAdvertising();
    pAdvertising->addServiceUUID(SERVICE_UUID);  // Какой сервис рекламируем
    pAdvertising->setScanResponse(true);         // Разрешаем сканирование
    pAdvertising->setMinPreferred(0x06);         // Настройки для совместимости
    pAdvertising->setMinPreferred(0x12);         // с iPhone
    
    // 9. Запускаем рекламу
    BLEDevice::startAdvertising();
    
    Serial.println("BLE advertising started!");
}

/*
 * Отправка данных (строки) клиенту через уведомления
 * Данные отправляются ТОЛЬКО если клиент подключён
 */
void sendDataToClient(String data) {
    if (deviceConnected) {
        pCharacteristic->setValue(data.c_str());  // Кладём данные в характеристику
        pCharacteristic->notify();                // Отправляем уведомление клиенту
        Serial.print("Sent: ");
        Serial.println(data);
    } else {
        Serial.println("No client connected");
    }
}

// ============================================================================
// ФУНКЦИИ РАБОТЫ С КНОПКАМИ
// ============================================================================

/*
 * Настройка пинов для кнопок
 * INPUT_PULLUP - включает внутренний подтягивающий резистор
 * Это значит, что пин по умолчанию HIGH, а при нажатии становится LOW
 */
void setupButtons() {
    pinMode(BTN_UP, INPUT_PULLUP);    // Кнопка "+1"
    pinMode(BTN_DOWN, INPUT_PULLUP);  // Кнопка "-1"
    pinMode(LED_BUILTIN, OUTPUT);     // LED как выход
    
    setLED(false);  // Начинаем с выключенным LED
}

/*
 * Проверка нажатий кнопок с подавлением дребезга (debouncing)
 * Дребезг - это когда кнопка при нажатии быстро "щёлкает" несколько раз
 * Мы используем задержку 50 мс чтобы игнорировать ложные срабатывания
 */
void checkButtons() {
    static unsigned long lastDebounceTime = 0;  // Время последнего срабатывания
    static int lastButtonStateUp = HIGH;        // Предыдущее состояние кнопки UP
    static int lastButtonStateDown = HIGH;      // Предыдущее состояние кнопки DOWN
    
    unsigned long currentTime = millis();       // Текущее время в миллисекундах
    
    // Читаем текущие состояния кнопок
    int upState = digitalRead(BTN_UP);
    int downState = digitalRead(BTN_DOWN);
    
    // Обработка кнопки UP (D16) - нажата когда LOW
    if (upState == LOW && lastButtonStateUp == HIGH && (currentTime - lastDebounceTime) > 50) {
        counter++;                               // Увеличиваем счётчик
        updateOLEDButton("D16 (UP)", counter);   // Показываем на OLED
        sendDataToClient("BUTTON_UP:" + String(counter));  // Отправляем клиенту
        lastDebounceTime = currentTime;          // Запоминаем время
    }
    
    // Обработка кнопки DOWN (D4)
    if (downState == LOW && lastButtonStateDown == HIGH && (currentTime - lastDebounceTime) > 50) {
        counter--;                               // Уменьшаем счётчик
        updateOLEDButton("D4 (DOWN)", counter);
        sendDataToClient("BUTTON_DOWN:" + String(counter));
        lastDebounceTime = currentTime;
    }
    
    // Сохраняем текущие состояния для следующего цикла
    lastButtonStateUp = upState;
    lastButtonStateDown = downState;
}

// ============================================================================
// ОСНОВНАЯ ПРОГРАММА
// ============================================================================

/*
 * setup() - выполняется один раз при запуске
 */
void setup() {
    Serial.begin(115200);  // Запускаем Serial порт для отладки
    delay(1000);
    Serial.println("\n\nStarting ESP32 BLE Demo...");
    
    initOLED();       // Инициализируем дисплей
    setupButtons();   // Настраиваем кнопки
    setupBLE();       // Запускаем BLE сервер
    
    updateOLED("WAITING", counter);  // Показываем ожидание подключения
    Serial.println("Setup complete!");
}

/*
 * loop() - выполняется бесконечно после setup()
 */
void loop() {
    checkButtons();   // Постоянно проверяем кнопки
    delay(10);        // Небольшая задержка для стабильности (10 мс)
}