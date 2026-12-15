/*
 * Video YouTube (Short): https://youtube.com/shorts/Ai08AW3pyhM
 * Channel: Sagalana — https://www.youtube.com/@sagalana8347
 */

// Tester Kontinuitas Kabel — ESP32 + buzzer + LED
// ============================================================
// Cara kerja (prinsip pembagi tegangan):
//   3V3 --[R uji 1k]--o PROBE A --[kabel yang diuji]-- PROBE B -- GND
//                          |
//                       GPIO34 (ADC)
//
// Arus uji kecil (maks 3,3 mA) mengalir dari 3V3 lewat resistor uji,
// lalu lewat kabel yang diuji menuju GND. Tegangan di titik PROBE A
// dibaca ADC ESP32:
//   - Kabel NYAMBUNG (resistansi mendekati 0 ohm):
//     hampir semua tegangan jatuh di resistor uji, titik PROBE A
//     mendekati 0 V -> ADC kecil -> buzzer BUNYI + LED menyala.
//   - Kabel PUTUS (resistansi tak hingga):
//     tidak ada arus, titik PROBE A tertarik ke 3V3 lewat resistor
//     uji -> ADC mendekati 4095 -> buzzer DIAM + LED mati.
//   - Kabel rusak sebagian (resistansi puluhan ohm):
//     tegangan di PROBE A naik sebanding resistansi kabel.
//     V = 3,3 V x Rkabel / (Ruji + Rkabel).
//
// Ambang (dihitung dari rumus di atas, bukan tebakan):
//   ADC 300 -> V = 0,24 V -> Rkabel sekitar 79 ohm  (batas NYAMBUNG)
//   ADC 500 -> V = 0,40 V -> Rkabel sekitar 139 ohm (batas PUTUS)
// Di antara keduanya ada hysteresis supaya buzzer tidak berdecit
// saat resistansi kabel berada tepat di ambang.
//
// Tombol kalibrasi (opsional): tekan dengan KEDUA PROBE TERBUKA
// (tidak menyentuh apa pun) untuk mengukur ulang nilai ADC saat
// terbuka, lalu ambang dihitung ulang sebagai 8% dan 13% dari
// nilai terbuka itu. Berguna bila tegangan catu tidak persis 3,3 V.
//
// Keamanan: arus uji dibatasi resistor 1k (maks 3,3 mA), jadi aman
// untuk kabel tipis. JANGAN sambungkan probe ke tegangan luar
// (mis. kabel bertegangan PLN) — alat ini hanya untuk kabel mati.
//
// Pin (sesuai skema schematic.png):
//   GPIO34  : ADC, titik PROBE A (input-only, ADC1_CH6)
//   GPIO26  : basis transistor 2N2222 -> buzzer aktif 5V (via kolektor)
//   GPIO25  : LED hijau (seri resistor 220 ohm ke GND)
//   GPIO15  : tombol kalibrasi (INPUT_PULLUP, aktif LOW)
//   PROBE B : langsung ke GND
//
// Video penjelasan (60 detik):
// https://github.com/oerban70-cloud/tester-kontinuitas-kabel
// (link video menyusul setelah upload)

// ---------- Pin ----------
const uint8_t PIN_ADC          = 34;  // GPIO34, ADC1_CH6 (input-only)
const uint8_t PIN_BUZZER       = 26;  // GPIO26 -> resistor basis 1k -> 2N2222
const uint8_t PIN_LED          = 25;  // GPIO25 -> resistor 220 ohm -> LED -> GND
const uint8_t PIN_TOMBOL_KALIB = 15;  // GPIO15, INPUT_PULLUP, aktif LOW

// ---------- Pembagi tegangan ----------
const uint16_t RESISTOR_UJI_OHM = 1000;  // resistor uji 1k antara 3V3 dan PROBE A
const uint16_t ADC_MAKS         = 4095;  // ADC ESP32 12-bit
const uint16_t TEGANGAN_REF_MV  = 3300;  // referensi ADC 3,3 V

// ---------- Ambang ADC (hysteresis) ----------
// Nilai default: ADC terbuka ~4095, jadi ambang = 8% dan 13% dari 4095.
// ADC 300  -> tegangan 0,24 V -> resistansi kabel sekitar 79 ohm.
// ADC 500  -> tegangan 0,40 V -> resistansi kabel sekitar 139 ohm.
const uint16_t AMBANG_NYAMBUNG_DEFAULT = 300;  // di bawah ini = NYAMBUNG
const uint16_t AMBANG_PUTUS_DEFAULT    = 500;  // di atas ini = PUTUS
const uint8_t  PERSEN_AMBANG_NYAMBUNG = 8;     // % dari ADC terbuka
const uint8_t  PERSEN_AMBANG_PUTUS    = 13;    // % dari ADC terbuka
const uint16_t AMBANG_MIN             = 100;   // penjepit bawah hasil kalibrasi
const uint16_t AMBANG_MAKS            = 800;   // penjepit atas hasil kalibrasi

// ---------- Debounce ----------
// Status baru hanya diterima setelah 3 bacaan berturut-turut yang sama,
// tiap bacaan berjarak 10 ms. Mencegah buzzer berdecit saat probe
// baru ditempel atau resistansi kabel goyang di ambang.
const uint8_t  JUMLAH_BACA_DEBOUNCE = 3;
const uint16_t JEDA_BACA_MS         = 10;

// ---------- Kalibrasi ----------
const uint8_t  JUMLAH_BACA_KALIBRASI = 10;   // rata-rata 10 bacaan saat terbuka
const uint16_t JEDA_TOMBOL_MS       = 50;   // debounce tombol kalibrasi
const uint16_t INTERVAL_CETAK_MS    = 500;  // cetak status tiap 500 ms

// ---------- State ----------
uint16_t ambangNyambung = AMBANG_NYAMBUNG_DEFAULT;
uint16_t ambangPutus    = AMBANG_PUTUS_DEFAULT;
bool kabelNyambungSaatIni = false;  // status yang sudah lolos debounce
uint8_t hitungBacaanSama = 0;       // bacaan berturut-turut yang sependapat
bool tombolSebelumnyaDitekan = false;
uint32_t waktuCetakBerikutnya = 0;

void setup() {
  Serial.begin(115200);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_LED, OUTPUT);
  pinMode(PIN_TOMBOL_KALIB, INPUT_PULLUP);
  analogReadResolution(12);  // ADC 12-bit, 0..4095
  digitalWrite(PIN_BUZZER, LOW);
  digitalWrite(PIN_LED, LOW);
  Serial.println("Tester kontinuitas kabel siap.");
  Serial.println("Tempel kedua probe ke ujung kabel yang sama.");
  Serial.println("Tekan tombol kalibrasi (probe terbuka) untuk kalibrasi ulang.");
  cetakAmbang();
}

void loop() {
  // 1. Baca ADC beberapa kali, ambil rata-rata supaya stabil.
  uint16_t adc = bacaAdcRataRata(JUMLAH_BACA_DEBOUNCE);

  // 2. Tentukan status mentah dengan hysteresis:
  //    di bawah ambangNyambung -> nyambung; di atas ambangPutus -> putus;
  //    di antara keduanya -> pertahankan status lama (zona mati).
  bool nyambungMentah = kabelNyambungSaatIni;
  if (adc < ambangNyambung) {
    nyambungMentah = true;
  } else if (adc > ambangPutus) {
    nyambungMentah = false;
  }

  // 3. Debounce: status baru diterima setelah 3 bacaan yang sependapat.
  if (nyambungMentah == kabelNyambungSaatIni) {
    hitungBacaanSama = 0;
  } else if (++hitungBacaanSama >= JUMLAH_BACA_DEBOUNCE) {
    kabelNyambungSaatIni = nyambungMentah;
    hitungBacaanSama = 0;
    aturOutput(kabelNyambungSaatIni);
    cetakStatus(adc);
  }

  // 4. Tombol kalibrasi: tekan sekali saat kedua probe TERBUKA.
  cekTombolKalibrasi();

  // 5. Cetak status berkala (ADC + perkiraan resistansi kabel).
  if (millis() >= waktuCetakBerikutnya) {
    waktuCetakBerikutnya = millis() + INTERVAL_CETAK_MS;
    cetakStatus(adc);
  }

  delay(JEDA_BACA_MS);
}

// Membaca ADC beberapa kali lalu merata-ratakan, supaya goyangan kecil
// pada probe tidak langsung mengubah hasil.
uint16_t bacaAdcRataRata(uint8_t jumlah) {
  uint32_t total = 0;
  for (uint8_t i = 0; i < jumlah; i++) {
    total += analogRead(PIN_ADC);
    delay(2);
  }
  return (uint16_t)(total / jumlah);
}

// Buzzer bunyi kontinyu + LED menyala saat nyambung; keduanya mati saat putus.
void aturOutput(bool nyambung) {
  digitalWrite(PIN_BUZZER, nyambung ? HIGH : LOW);
  digitalWrite(PIN_LED, nyambung ? HIGH : LOW);
}

// Tombol ditekan (aktif LOW, debounce 50 ms) -> kalibrasi ulang ambang.
// Syarat: kedua probe TIDAK menyentuh apa pun saat tombol ditekan.
void cekTombolKalibrasi() {
  bool ditekan = (digitalRead(PIN_TOMBOL_KALIB) == LOW);
  if (ditekan && !tombolSebelumnyaDitekan) {
    delay(JEDA_TOMBOL_MS);
    if (digitalRead(PIN_TOMBOL_KALIB) == LOW) {
      kalibrasiAmbang();
    }
  }
  tombolSebelumnyaDitekan = ditekan;
}

void kalibrasiAmbang() {
  uint16_t adcTerbuka = bacaAdcRataRata(JUMLAH_BACA_KALIBRASI);
  // Probe terbuka normalnya membaca mendekati ADC penuh (4095).
  // Kalau nilainya terlalu rendah, probe mungkin sedang menyentuh
  // sesuatu — batalkan kalibrasi supaya ambang tidak rusak.
  if (adcTerbuka < 3000) {
    Serial.println("Kalibrasi batal: probe harus TERBUKA saat tombol ditekan.");
    return;
  }
  ambangNyambung = constrain((adcTerbuka * PERSEN_AMBANG_NYAMBUNG) / 100,
                            AMBANG_MIN, AMBANG_MAKS);
  ambangPutus = constrain((adcTerbuka * PERSEN_AMBANG_PUTUS) / 100,
                          AMBANG_MIN, AMBANG_MAKS);
  Serial.print("Kalibrasi selesai. ADC terbuka = ");
  Serial.println(adcTerbuka);
  cetakAmbang();
}

void cetakAmbang() {
  Serial.print("Ambang nyambung ADC < ");
  Serial.print(ambangNyambung);
  Serial.print(", ambang putus ADC > ");
  Serial.println(ambangPutus);
}

// Mencetak status + perkiraan resistansi kabel (ohm) dari rumus pembagi
// tegangan: Rkabel = Ruji x V / (3,3 - V). Bila ADC mendekati penuh,
// kabel dianggap terbuka dan resistansi tidak dihitung.
void cetakStatus(uint16_t adc) {
  Serial.print("ADC=");
  Serial.print(adc);
  Serial.print("  ");
  if (adc >= ADC_MAKS - 5) {
    Serial.print("PUTUS (terbuka)");
  } else {
    uint32_t teganganMv = (uint32_t)adc * TEGANGAN_REF_MV / ADC_MAKS;
    uint32_t resistansiOhm =
        (uint32_t)RESISTOR_UJI_OHM * teganganMv / (TEGANGAN_REF_MV - teganganMv);
    Serial.print("R kabel sekitar ");
    Serial.print(resistansiOhm);
    Serial.print(" ohm  ");
    Serial.print(kabelNyambungSaatIni ? "NYAMBUNG - buzzer bunyi"
                                      : "PUTUS - buzzer diam");
  }
  Serial.println();
}
