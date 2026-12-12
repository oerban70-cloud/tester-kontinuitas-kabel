# Tester Kontinuitas Kabel — ESP32 + Buzzer

Kabel putus di tengah tapi luarnya mulus? Alat kecil ini langsung bunyi
saat kabelmu nyambung. Dua probe, satu resistor, dan buzzer — tanpa layar,
tanpa menebak-nebak, tanpa membongkar isolasi.

Video penjelasan (60 detik):
https://youtube.com/shorts/Ai08AW3pyhM

## Komponen

| Bagian | Keterangan |
|---|---|
| ESP32 DevKit | Otak alat, baca ADC + bunyikan buzzer |
| Resistor 1 kΩ | Resistor uji — pembatas arus sekaligus pembagi tegangan |
| Buzzer aktif 5V | Bunyi kontinyu saat kabel nyambung |
| Transistor 2N2222 | Saklar buzzer (ESP32 tidak cukup kuat drive buzzer langsung) |
| Resistor 1 kΩ | Resistor basis transistor |
| LED hijau + resistor 220 Ω | Menyala saat kabel nyambung |
| Tombol | Kalibrasi ulang ambang (opsional) |
| 2 probe uji | Jepit buaya / jarum probe ke ujung kabel |

## Wiring

| Dari | Ke |
|---|---|
| ESP32 3V3 | Resistor uji 1 kΩ → titik PROBE A |
| PROBE A | Ujung kabel 1 (yang diuji) |
| Ujung kabel 2 (yang diuji) | PROBE B |
| PROBE B | GND ESP32 |
| Titik PROBE A | ESP32 GPIO34 (ADC) |
| ESP32 GPIO26 | Resistor basis 1 kΩ → basis 2N2222 |
| Buzzer + | ESP32 VIN 5V |
| Buzzer − | Kolektor 2N2222 |
| Emitor 2N2222 | GND |
| ESP32 GPIO25 | LED hijau (seri 220 Ω ke GND) |
| ESP32 GPIO15 | Tombol kalibrasi → GND (INPUT_PULLUP, aktif LOW) |
| Semua GND | Digabung |

Skema lengkap: [schematic.png](schematic.png)

## Cara kerja

Rangkaiannya adalah pembagi tegangan:

```
3V3 --[R uji 1k]--o PROBE A --[kabel yang diuji]-- PROBE B -- GND
                      |
                   GPIO34 (ADC)
```

Arus uji kecil (maksimum 3,3 mA, dibatasi resistor 1 kΩ) mengalir dari
3V3 lewat resistor uji, lalu lewat kabel yang diuji menuju GND. Tegangan
di titik PROBE A dibaca ADC ESP32 (12-bit, 0–4095):

- **Kabel nyambung** (resistansi mendekati 0 ohm): hampir semua tegangan
  jatuh di resistor uji, titik PROBE A mendekati 0 V → ADC kecil →
  buzzer bunyi kontinyu + LED hijau menyala.
- **Kabel putus** (resistansi tak hingga): tidak ada arus, titik PROBE A
  tertarik ke 3V3 lewat resistor uji → ADC mendekati 4095 → buzzer diam
  + LED mati.
- **Kabel rusak sebagian**: tegangan di PROBE A naik sebanding resistansi
  kabel, mengikuti rumus `V = 3,3 V × Rkabel / (Ruji + Rkabel)`.

Ambang ADC (dihitung dari rumus di atas, dengan hysteresis supaya buzzer
tidak berdecit di ambang):

| Ambang | Nilai ADC | Tegangan | Resistansi kabel |
|---|---|---|---|
| Nyambung (di bawah ini) | 300 | 0,24 V | sekitar 79 ohm |
| Putus (di atas ini) | 500 | 0,40 V | sekitar 139 ohm |

Di antara kedua ambang ada zona mati: status terakhir dipertahankan.
Status baru juga harus lolos debounce — 3 bacaan berturut-turut yang
sependapat, tiap bacaan berjarak 10 ms — supaya probe yang baru ditempel
tidak membuat buzzer berdecit.

### Kalibrasi

Tekan tombol kalibrasi dengan **kedua probe TERBUKA** (tidak menyentuh
apa pun). Alat mengukur ADC saat terbuka, lalu menghitung ulang ambang
sebagai 8% (nyambung) dan 13% (putus) dari nilai terbuka itu. Berguna
bila tegangan catu tidak persis 3,3 V. Kalau probe sedang menyentuh
sesuatu saat tombol ditekan, kalibrasi dibatalkan.

## Konfigurasi

Semua pengaturan ada di atas sketch sebagai konstanta bernama
(`PIN_ADC`, `RESISTOR_UJI_OHM`, `AMBANG_NYAMBUNG_DEFAULT`,
`AMBANG_PUTUS_DEFAULT`, `JUMLAH_BACA_DEBOUNCE`) — tidak ada magic
number di dalam logika. Serial monitor (115200 baud) mencetak ADC,
perkiraan resistansi kabel, dan status NYAMBUNG / PUTUS tiap 500 ms.

## Compile terverifikasi

- Board: ESP32 DevKit, Arduino core 4.0.0, arduino-cli 1.6.0
- Sketch: 300.649 byte (22%) dari program storage
- RAM: 23.328 byte (7%) dari dynamic memory
- Library tambahan: tidak ada (hanya Arduino core)

## Batasan

- Hanya untuk kabel **mati** (tanpa tegangan). JANGAN sambungkan probe
  ke kabel bertegangan (mis. kabel PLN) — pin ADC ESP32 bisa rusak.
- Alat ini membedakan nyambung / putus, bukan mengukur resistansi
  presisi — angka ohm di Serial monitor adalah perkiraan dari rumus
  pembagi tegangan.
- Ambang default menganggap kabel bagus di bawah sekitar 79 ohm.
  Kabel sangat panjang atau sambungan berkarat bisa terbaca putus;
  kalibrasi ulang atau naikkan ambang di sketch bila perlu.
