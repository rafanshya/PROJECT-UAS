#include <stdio.h>
#include <math.h>

/* ============================================================
 * BAGIAN 1: KONFIGURASI PREPROCESSOR, ENUM, UNION & STRUCT
 * ============================================================ */
#define MAX_SEL                 6
#define TEGANGAN_NOMINAL_SEL    3.70f
#define BATAS_TEGANGAN_BAWAH    3.00f
#define BATAS_TEGANGAN_ATAS     4.20f
#define BATAS_SUHU_MAKS         45.00f
#define BATAS_IMBALANCE         0.20f

/* Macro berparameter */
#define WATT_KE_MILIWATT(p)     ((p) * 1000.0f)
#define CEK_OVER_TEMP(suhu)     ((suhu) > BATAS_SUHU_MAKS)

/* Hapus atau beri komentar baris di bawah jika ingin mematikan mode debug */
#define MODE_DEBUG

enum StatusBaterai {
    AMAN = 0,
    PERLU_BALANCING = 1,
    BAHAYA_CUTOFF = 2
};

union InfoTeknis {
    int jumlahSiklus;
    float kapasitasAh;
};

typedef struct {
    int bulan;
    int tahun;
} TanggalKalibrasi;

typedef struct {
    int nomorSel;
    float tegangan;
    float arus;
    float suhu;
    float daya;
    int statusAlarm;
} DataSel;

typedef struct {
    char kodePack;
    int nomorSeri;
    int jumlahSel;
    float totalTegangan;
    float rataTegangan;
    float selisihImbalance;
    enum StatusBaterai status;
    TanggalKalibrasi kalibrasi;
    DataSel daftarSel[MAX_SEL];
    float tabelSensor[MAX_SEL][3]; /* Array 2D: [sel][0=V, 1=I, 2=Suhu] */
} PaketBaterai;

/* Prototipe Fungsi */
void inputDataBaterai(PaketBaterai *pPack);
void analisisKondisiBaterai(PaketBaterai *pPack);
void simpanLaporanTeks(const PaketBaterai *pPack);
void bacaRiwayatTeks(void);
void kelolaBackupBiner(PaketBaterai *pPack, int modeBaca);

/* ============================================================
 * BAGIAN 2: INPUT DATA, VALIDASI & KALKULASI AWAL
 * ============================================================ */
void inputDataBaterai(PaketBaterai *pPack) {
    const float FAKTOR_KALIBRASI = 1.00f;
    union InfoTeknis info;
    double dayaTotalPack = 0.0;

    printf("\n=== INPUT DATA PAKET BATERAI ===\n");
    printf("Kode Pack Baterai (1 huruf, mis. A) : ");
    scanf(" %c", &pPack->kodePack);

    printf("Nomor Seri Pack                     : ");
    scanf("%d", &pPack->nomorSeri);

    printf("Bulan & Tahun Kalibrasi (mm yyyy)   : ");
    scanf("%d %d", &pPack->kalibrasi.bulan, &pPack->kalibrasi.tahun);

    printf("Jumlah Siklus Pemakaian Baterai     : ");
    scanf("%d", &info.jumlahSiklus);

    /* Validasi jumlah sel menggunakan while loop */
    pPack->jumlahSel = 0;
    while (pPack->jumlahSel < 1 || pPack->jumlahSel > MAX_SEL) {
        printf("Jumlah Sel Baterai (1 - %d)          : ", MAX_SEL);
        scanf("%d", &pPack->jumlahSel);
        if (pPack->jumlahSel < 1 || pPack->jumlahSel > MAX_SEL) {
            printf("Input tidak valid! Masukkan angka antara 1 sampai %d.\n", MAX_SEL);
        }
    }

    /* Cek jadwal balancing dengan operator modulus % */
    if (info.jumlahSiklus % 2 == 0) {
        printf("[Info] Siklus ke-%d (genap): Direkomendasikan pengecekan balancing.\n", info.jumlahSiklus);
    } else {
        printf("[Info] Siklus ke-%d (ganjil): Pengecekan rutin standar.\n", info.jumlahSiklus);
    }

    /* Akuisisi data tiap sel dengan for loop */
    for (int i = 0; i < pPack->jumlahSel; i++) {
        pPack->daftarSel[i].nomorSel = i + 1;
        printf("\n--- Pengukuran Sel ke-%d ---\n", i + 1);

        printf("Tegangan Sel (V) : ");
        scanf("%f", &pPack->daftarSel[i].tegangan);
        pPack->daftarSel[i].tegangan *= FAKTOR_KALIBRASI;

        printf("Arus Beban (A)   : ");
        scanf("%f", &pPack->daftarSel[i].arus);

        printf("Suhu Sel (C)     : ");
        scanf("%f", &pPack->daftarSel[i].suhu);

        /* Hitung daya P = V * I & simpan ke Array 2D */
        pPack->daftarSel[i].daya = pPack->daftarSel[i].tegangan * pPack->daftarSel[i].arus;
        dayaTotalPack += (double)pPack->daftarSel[i].daya;

        pPack->tabelSensor[i][0] = pPack->daftarSel[i].tegangan;
        pPack->tabelSensor[i][1] = pPack->daftarSel[i].arus;
        pPack->tabelSensor[i][2] = pPack->daftarSel[i].suhu;
    }

    #ifdef MODE_DEBUG
    printf("\n[DEBUG] Ukuran Struct PaketBaterai : %zu byte\n", sizeof(PaketBaterai));
    printf("[DEBUG] Ukuran Union InfoTeknis    : %zu byte\n", sizeof(union InfoTeknis));
    printf("[DEBUG] Total Daya Pack            : %.2f W (%.0f mW)\n",
           dayaTotalPack, WATT_KE_MILIWATT((float)dayaTotalPack));
    #endif
}

/* ============================================================
 * BAGIAN 3: ANALISIS STATISTIK ARRAY 2D & DETEKSI ALARM
 * ============================================================ */
void analisisKondisiBaterai(PaketBaterai *pPack) {
    float bufferTegangan[MAX_SEL];
    int kapasitasBuffer = sizeof(bufferTegangan) / sizeof(bufferTegangan[0]);
    int n = (pPack->jumlahSel <= kapasitasBuffer) ? pPack->jumlahSel : kapasitasBuffer;

    for (int i = 0; i < n; i++) {
        bufferTegangan[i] = pPack->daftarSel[i].tegangan;
    }

    /* Penjelajahan array menggunakan Pointer Arithmetic */
    float *pTeg = bufferTegangan;
    float total = 0.0f;
    float vMaks = *pTeg;
    float vMin = *pTeg;
    int adaBahaya = 0;

    for (int i = 0; i < n; i++) {
        float vSaatIni = *(pTeg + i);
        float suhuSaatIni = pPack->daftarSel[i].suhu;
        total += vSaatIni;

        if (vSaatIni > vMaks) vMaks = vSaatIni;
        if (vSaatIni < vMin) vMin = vSaatIni;

        /* Deteksi ambang batas tiap sel */
        if (vSaatIni < BATAS_TEGANGAN_BAWAH || vSaatIni > BATAS_TEGANGAN_ATAS || CEK_OVER_TEMP(suhuSaatIni)) {
            pPack->daftarSel[i].statusAlarm = 1;
            adaBahaya = 1;
        } else {
            pPack->daftarSel[i].statusAlarm = 0;
        }
    }

    pPack->totalTegangan = total;
    pPack->rataTegangan = total / (float)n;
    pPack->selisihImbalance = vMaks - vMin;

    /* Tampilkan tabel 2D menggunakan Nested For Loop */
    printf("\n=== TABEL MATRIKS SENSOR (V | I | SUHU) ===\n");
    for (int i = 0; i < n; i++) {
        printf("Sel %d : ", i + 1);
        for (int j = 0; j < 3; j++) {
            printf("%7.2f ", pPack->tabelSensor[i][j]);
        }
        printf("| Alarm: %s\n", pPack->daftarSel[i].statusAlarm ? "AKTIF" : "OK");
    }

    /* Keputusan bertingkat (Nested If) */
    if (!adaBahaya && pPack->selisihImbalance <= BATAS_IMBALANCE) {
        pPack->status = AMAN;
    } else {
        if (!adaBahaya && pPack->selisihImbalance > BATAS_IMBALANCE) {
            pPack->status = PERLU_BALANCING;
        } else {
            pPack->status = BAHAYA_CUTOFF;
        }
    }

    printf("\n=== RINGKASAN ANALISIS PACK %c-%03d ===\n", pPack->kodePack, pPack->nomorSeri);
    printf("Total Tegangan  : %.2f V | Rata-rata : %.2f V\n", pPack->totalTegangan, pPack->rataTegangan);
    printf("Maksimum        : %.2f V | Minimum   : %.2f V | Selisih : %.2f V\n", vMaks, vMin, pPack->selisihImbalance);

    if (pPack->status == AMAN) {
        printf("STATUS AKHIR    : AMAN (Semua parameter normal)\n");
    } else if (pPack->status == PERLU_BALANCING) {
        printf("STATUS AKHIR    : PERLU BALANCING (Selisih > %.2f V)\n", BATAS_IMBALANCE);
        printf("Urutan cek sel  : ");
        for (int i = n; i >= 1; i--) {
            printf("Sel-%d ", i);
        }
        printf("\n");
    } else {
        printf("STATUS AKHIR    : BAHAYA! AKTIFKAN CUT-OFF PROTEKSI!\n");
    }
}

/* ============================================================
 * BAGIAN 4: FILE I/O (TEKS & BINER) DAN MENU UTAMA
 * ============================================================ */
void simpanLaporanTeks(const PaketBaterai *pPack) {
    FILE *fp = fopen("riwayat_baterai.txt", "a");
    if (fp == NULL) {
        printf("Error: Gagal membuka file riwayat_baterai.txt!\n");
        return;
    }

    fprintf(fp, "%c %d %d %.2f %.2f %.2f %d\n",
            pPack->kodePack, pPack->nomorSeri, pPack->jumlahSel,
            pPack->totalTegangan, pPack->rataTegangan,
            pPack->selisihImbalance, pPack->status);

    fclose(fp);
    printf("[File Teks] Laporan berhasil ditambahkan ke riwayat_baterai.txt\n");
}

void bacaRiwayatTeks(void) {
    FILE *fp = fopen("riwayat_baterai.txt", "r");
    if (fp == NULL) {
        printf("\nBelum ada riwayat tersimpan (riwayat_baterai.txt tidak ditemukan).\n");
        return;
    }

    char kode;
    int seri, sel, status, baris = 0;
    float vTot, vRata, vDiff;

    printf("\n=== RIWAYAT PENGECEKAN BATERAI ===\n");
    while (fscanf(fp, " %c %d %d %f %f %f %d", &kode, &seri, &sel, &vTot, &vRata, &vDiff, &status) != EOF) {
        baris++;
        printf("%d. Pack %c-%03d (%d Sel) | V_tot: %.2f V | V_avg: %.2f V | Diff: %.2f V | Status: %d\n",
               baris, kode, seri, sel, vTot, vRata, vDiff, status);
    }

    if (baris == 0) printf("File riwayat masih kosong.\n");
    fclose(fp);
}

void kelolaBackupBiner(PaketBaterai *pPack, int modeBaca) {
    FILE *fp = fopen("backup_baterai.bin", modeBaca ? "rb" : "wb");
    if (fp == NULL) {
        printf("Error: File backup_baterai.bin tidak dapat diakses!\n");
        return;
    }

    if (modeBaca == 0) {
        fwrite(pPack, sizeof(PaketBaterai), 1, fp);
        printf("[File Biner] Backup data mentah tersimpan ke backup_baterai.bin\n");
    } else {
        if (fread(pPack, sizeof(PaketBaterai), 1, fp) == 1) {
            printf("\n[File Biner] Data Pack %c-%03d berhasil dimuat ulang!\n",
                   pPack->kodePack, pPack->nomorSeri);
            analisisKondisiBaterai(pPack);
        }
    }
    fclose(fp);
}

int main(void) {
    PaketBaterai packAktif;
    int pilihanMenu = 0;

    while (pilihanMenu != 4) {
        printf("\n============================================\n");
        printf("   PROGRAM PENGECEKAN KONDISI BATERAI\n");
        printf("============================================\n");
        printf("1. Input & Cek Kondisi Baterai Baru\n");
        printf("2. Lihat Riwayat Laporan (File Teks)\n");
        printf("3. Muat & Analisis Ulang Backup (File Biner)\n");
        printf("4. Keluar\n");
        printf("Pilih menu (1-4): ");
        scanf("%d", &pilihanMenu);

        if (pilihanMenu == 1) {
            inputDataBaterai(&packAktif);
            analisisKondisiBaterai(&packAktif);
            simpanLaporanTeks(&packAktif);
            kelolaBackupBiner(&packAktif, 0);
        } else if (pilihanMenu == 2) {
            bacaRiwayatTeks();
        } else if (pilihanMenu == 3) {
            kelolaBackupBiner(&packAktif, 1);
        } else if (pilihanMenu == 4) {
            printf("Program selesai. Terima kasih.\n");
        } else {
            printf("Pilihan tidak valid, silakan masukkan angka 1-4.\n");
        }
    }

    return 0;
}