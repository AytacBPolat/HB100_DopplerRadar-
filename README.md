# HB100 Doppler Radar Hız Ölçer (STM32 Nucleo-F072RB)

Bu proje, **HB100** X-band (10.525 GHz) Doppler radar modülü kullanarak hareketli nesnelerin hızını ölçen ve sonucu **1602A (16x2)** karakter LCD ekranda gösteren gömülü sistem uygulamasıdır. **STM32 Nucleo-F072RB** geliştirme kartı üzerinde **STM32CubeMX** ve **Keil MDK-ARM V5** ile geliştirilmiştir.

## Özet

HB100 radar sensöründen gelen düşük genlikli IF (Doppler) sinyali **LM358** yükselteç modülü ile güçlendirilir ve STM32F072RB'nin **ADC1 (`PA0`)** girişinden `10 kHz` hızında örneklenir. `0.5 s` uzunluğundaki ölçüm penceresinde otomatik histerezis eşiği kullanılarak yükselen geçişler sayılır, Doppler frekansı (`Hz`) ve hız (`km/h`) hesaplanarak 4-bit paralel modda sürülen 16x2 LCD ekrana yazdırılır.

```text
HB100 -> LM358 Yükselteç Modülü -> PA0 (ADC_IN0) -> Frekans & Hız Hesabı -> 1602A LCD
```

## Kullanılan Donanım

- **Geliştirme Kartı:** STM32 Nucleo-F072RB (`STM32F072RBT6`, ARM Cortex-M0, 48 MHz)
- **Radar Sensörü:** HB100 Doppler Radar Modülü (10.525 GHz, ~`19.49 Hz / (km/h)`)
- **Analog Yükselteç:** LM358 tabanlı yükselteç modülü
- **Ekran:** 1602A (16x2) karakter LCD (4-bit paralel bağlantı)

## Pin Bağlantıları

| Modül / İşlev | Pin | STM32 Pini | Nucleo Etiketi |
| --- | --- | --- | --- |
| LM358 Analog Çıkışı | OUT | `PA0` | `A0` (`ADC_IN0`) |
| LCD | `RS` | `PB4` | `D5` |
| LCD | `E` | `PB5` | `D4` |
| LCD | `D4` | `PB10` | `D6` |
| LCD | `D5` | `PA8` | `D7` |
| LCD | `D6` | `PA9` | `D8` |
| LCD | `D7` | `PC7` | `D9` |
| LCD | `RW` | `GND` | `GND` |
| ST-LINK / UART2 | TX / RX | `PA2` / `PA3` | Sanal COM (38400 baud, opsiyonel/yapılandırılmış) |

## Çevrebirim Yapılandırması

- **Sistem Saati:** `HSI48` (`48 MHz` SYSCLK / HCLK / PCLK1) + ADC için `HSI14`
- **ADC1:** 12-bit çözünürlük, `ADC_IN0` (`PA0`), `55.5 cycles` örnekleme süresi, başlangıçta kalibrasyon (`HAL_ADCEx_Calibration_Start`)
- **TIM6:** `Prescaler = 47` → `1 MHz` (`1 µs`) sayacı (örnekleme zamanlaması ve LCD gecikmeleri için)
- **USART2:** `38400` baud, 8N1 (CubeMX üzerinde yapılandırılmıştır; mevcut uygulama akışında aktif kullanılmamaktadır)

## Ölçüm Algoritması (`Core/Src/app.c`)

- **Örnekleme Hızı:** `10 kHz` (`SAMPLE_US = 100`)
- **Ölçüm Penceresi:** `0.5 s` (`N_SAMPLES = 5000`)
- **Otomatik Eşik (Histerezis):**
  - Önceki pencerenin ortalama değeri (`mid`) referans alınır.
  - Eşik değeri `p2p / 4` olarak güncellenir ve `[15, 400]` (yaklaşık `12 mV` – `320 mV`) aralığında sınırlandırılır.
- **Gürültü Filtreleme:**
  - Tepeden tepeye genlik `NOISE_P2P = 40` (~`32 mV`) altındaysa veya geçerli periyot sayısı `MIN_CROSSING = 4` altındaysa hareket yok kabul edilir (`0`).
- **Hız Hesabı:**
  - `f` (Hz) değeri ilk ve son yükselen eşik geçişi arasındaki süreden hesaplanır.
  - `Hız (km/h) = f / 19.49` (`HB100_HZ_PER_KMH_X100 = 1949`)
- **LCD Çıktısı:**
  - 1. Satır: `Hiz: X.Y km/h`
  - 2. Satır: `Frekans: Z Hz`

## Proje Yapısı

```text
HB100_RadarProject/
├── Core/
│   ├── Inc/
│   │   ├── app.h                  # Uygulama arayüzü (App_Init, App_Loop)
│   │   ├── main.h
│   │   ├── stm32f0xx_hal_conf.h
│   │   └── stm32f0xx_it.h
│   └── Src/
│       ├── app.c                  # Radar ölçüm, hız hesabı ve LCD sürücü kodu
│       ├── main.c                 # CubeMX tarafından üretilen başlangıç ve döngü
│       ├── stm32f0xx_hal_msp.c
│       ├── stm32f0xx_it.c
│       └── system_stm32f0xx.c
├── Drivers/                       # STM32F0 HAL sürücüleri ve gerekli CMSIS başlıkları
├── MDK-ARM/
│   ├── HB100_RadarProject.uvprojx # Keil uVision V5 proje dosyası
│   └── startup_stm32f072xb.s
└── HB100_RadarProject.ioc         # STM32CubeMX yapılandırma dosyası
```

## Derleme ve Yükleme

### Gereksinimler

- **Keil MDK-ARM V5** (proje µVision `V5.41.0.0`, ArmClang `V6.22` ile test edilmiştir)
- `ARM.CMSIS` ve `Keil.STM32F0xx_DFP` paketleri
- **STM32CubeMX** (`6.12.1` — yalnızca `.ioc` yapılandırmasını değiştirmek isterseniz)
- **ST-LINK** (Nucleo-F072RB üzerinde dahili bulunur)

### Adımlar

1. `MDK-ARM/HB100_RadarProject.uvprojx` dosyasını Keil µVision ile açın.
2. **Build** (`F7`) ile projeyi derleyin.
3. Nucleo-F072RB kartını USB ile bilgisayara bağlayıp **Load** (`F8`) ile yazılımı karta yükleyin.

Son doğrulanan derleme çıktısı:

```text
Program Size: Code=10214 RO-data=298 RW-data=20 ZI-data=2940
"HB100_RadarProject\HB100_RadarProject.axf" - 0 Error(s), 0 Warning(s).
```

## İletişim
- aytacbaran01@hotmail.com
