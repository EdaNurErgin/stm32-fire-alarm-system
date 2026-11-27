# FireAlarmSystem — Yangın Algılama ve Alarm Kontrol Sistemi

STM32F103C8Tx üzerinde HAL ve C kullanılarak geliştirilen teknik değerlendirme prototipi. Duman ve sıcaklık sensörlerinin ham ADC değerleri değerlendirilir.

## Çevre birimleri

| Birim | Yapılandırma |
|---|---|
| ADC1 | PA0 / IN0 duman, PA1 / IN1 sıcaklık; 12 bit, yazılım tetikleme, tek dönüşüm, 239.5 çevrim örnekleme |
| TIM2 | Dahili saat, prescaler 7199, period 9999, NVIC kesmesi etkin |
| GPIO | GPIOB üzerinde LED ve buzzer, push-pull, başlangıç LOW; reset girişi pull-up, aktif LOW |
| USART1 | UART durum bildirimi; pin ve baud ayarları mevcut .ioc ve usart.c dosyalarında |
| Saat | 8 MHz HSE varsayımıyla PLL x9, 72 MHz SYSCLK/TIM2, ADC 12 MHz |

TIM2 periyodu: (7199+1) × (9999+1) / 72000000 = 1 saniye. Kesme yalnızca ölçüm bayrağını ayarlar; ADC, durum kontrolü ve UART ana döngüde yürütülür. Reset butonu ana döngüde 50 ms debounce ile izlenir.

## Algoritma

- Duman eşiği 2000, sıcaklık eşiği 2500 (ham ADC sayımı; fiziksel birim değildir). Eşiğe eşit değer de aşım kabul edilir.
- Her sensör için bağımsız sayaç kullanılır. Eşik altındaki veya geçersiz ölçüm ilgili sayacı sıfırlar. Üç ardışık eşik aşımı alarmı tetikler.
- NORMAL: çıkışlar kapalı. ALARM: LED ve buzzer açık; güvenli manuel reset gerçekleşene kadar alarm korunur.
- FAULT: ADC HAL hatası veya 4095 üzerindeki veri; LED ve buzzer açık. Güvenli manuel reset gerekir. FAULT durumuna öncelik verilir.
- Reset sırasında yeni ölçüm alınır. İki değer de eşik altında ise NORMAL durumuna dönülür; aksi halde reset engellenir.
- UART örneği: `Smoke: 1000 | Temperature: 1200 | State: NORMAL`. Geçersiz değer `INVALID` olarak bildirilir.

## Derleme ve simülasyon

STM32CubeIDE ile mevcut FireAlarmSystem projesini açın ve Build Project çalıştırın. `SIMULATION_MODE` varsayılan olarak 0 (ADC); 1 yapılırsa `simulatedSmoke` ve `simulatedTemperature` değişkenleri kullanılır. Bu firmware modu yine hedef işlemci veya uygun emülatör gerektirir.

Donanımsız algoritma testi için Python 3 ve GCC bulunan bir terminalde `python tests/run_tests.py` çalıştırın. Test betiği main.c içindeki gerçek uygulama fonksiyonlarını çıkarır ve GPIO/tick çağrılarını taklit eder. `tests/test-results.txt` dosyası bu paket hazırlanırken alınan 12 başarılı kontrolü içerir. Test, ADC donanımını, UART fiziksel iletişimini, gerçek kesme zamanlamasını veya kart üzerinde çalışmayı doğrulamaz.

## Sınırlamalar

Bağlantı kopukluğu simülasyonda ADC_INVALID_VALUE ile temsil edilir. Gerçek analog girişin kopması her zaman geçersiz ADC sonucu üretmez; fiziksel kopukluk tespiti için sensöre uygun bias devresi ve doğrulanmış teşhis aralığı gerekir. Eşikler örnek amaçlıdır, kalibre edilmemiştir. Bu çalışma sertifikalı bir yangın alarm cihazı değildir. Fiziksel donanım testi yapılmamıştır.
