/*
 * Algoritmalar ve Programlama - Proje Ödevi (2026-2027 Güz)
 * Isıl Deney Simülasyonu - konsol tabanlı, yalnızca standart C
 *
 * Tasarım notları:
 *  - struct yok: malzeme verileri aynı indisli paralel dizilerde (0 = Alüminyum ... 7 = Cam).
 *  - Dizi elemanlarına erişim yalnızca pointer aritmetiği ile: *(dizi + i).
 *  - Her deneyin iki fonksiyonu var: girdiN() (okuma + doğrulama) ve deneyN() (hesap).
 *    Hangisinin çağrılacağı fonksiyon-işaretçisi tablolarıyla seçilir (menüde switch yok).
 *  - Negatif olamayan girdiler üçlü operatörle (?:) mutlak değere çevrilir; if/abs/fabs yok.
 *  - Sonuç dizisi her deneyde calloc ile ayrılır, yazdırıldıktan sonra free edilir.
 *
 * Derleme : gcc -std=c99 -Wall -Wextra -o isil_deney isil_deney.c -lm
 * Kaynak dosya UTF-8 kaydedilmelidir.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <math.h>

#ifdef _WIN32
#include <windows.h>
#endif

#define MALZEME_SAYISI 8
#define DENEY_SAYISI   9
#define C_SU           4186.0   /* suyun özgül ısısı, J/(kg·K) */

/* ------------------------------------------------------------------ */
/*  Deney meta verisi (paralel diziler, indis 0..8 = deney 1..9)       */
/* ------------------------------------------------------------------ */
static const char *deneyAdlari[DENEY_SAYISI] = {
    "Isı Miktarı", "Sıcaklık Değişimi", "Kütle Ölçüm", "Isı Sığası",
    "Boyca Uzama", "Hacimce Genleşme", "Isı İletimi", "Isıtıcı Süresi",
    "Isıl Denge (Kalorimetre)"
};
static const char *semboller[DENEY_SAYISI] = {
    "Q", "ΔT", "m", "C", "ΔL", "ΔV", "P", "t", "T_son"
};
static const char *birimler[DENEY_SAYISI] = {
    "J", "°C", "kg", "J/K", "mm", "cm³", "W", "s", "°C"
};

/* Oturum sayaçları */
static int gToplam = 0;
static int gSayac[DENEY_SAYISI] = {0};

/* Fonksiyon-işaretçisi türleri */
typedef void (*GirdiFn)(double *g);
typedef void (*HesapFn)(const double *g, const double *c, const double *rho,
                        const double *alfa, const double *k, double *sonuc);

/* ------------------------------------------------------------------ */
/*  Oturum özeti ve güvenli çıkış                                      */
/* ------------------------------------------------------------------ */
static void oturumuBitir(void)
{
    puts("\n========== OTURUM ÖZETİ ==========");
    printf("Toplam yapılan deney sayısı : %d\n", gToplam);
    for (int d = 0; d < DENEY_SAYISI; d++) {
        if (*(gSayac + d) > 0)
            printf("  Deney %d (%s) : %d kez\n", d + 1, *(deneyAdlari + d), *(gSayac + d));
    }
    puts("Program sonlandı. İyi çalışmalar!");
}

/* Girdi akışı kapanırsa (Ctrl+D / Ctrl+Z) program yine düzgün kapanır. */
static void girisBitti(void)
{
    puts("\n[BİLGİ] Giriş akışı sona erdi.");
    oturumuBitir();
    exit(EXIT_SUCCESS);
}

/* ------------------------------------------------------------------ */
/*  Düşük seviyeli girdi yardımcıları                                  */
/* ------------------------------------------------------------------ */
static void kirp(char *s)
{
    char *bas = s;
    while (isspace((unsigned char)*bas)) bas++;
    char *son = bas + strlen(bas);
    while (son > bas && isspace((unsigned char)*(son - 1))) son--;
    *son = '\0';
    memmove(s, bas, (size_t)(son - bas) + 1);
}

/* Bir satır okur; satır tampondan uzunsa kalanını atar. */
static void satirOku(char *tampon, int n)
{
    if (fgets(tampon, n, stdin) == NULL) girisBitti();
    if (strchr(tampon, '\n') == NULL) {
        int ch;
        while ((ch = getchar()) != '\n' && ch != EOF) { }
    }
    kirp(tampon);
}

/* Geçerli bir sayı girilene kadar sorar. Virgül de ondalık ayracı sayılır. */
static void sayiOku(const char *soru, double *deger)
{
    char tampon[128];
    for (;;) {
        printf("%s", soru);
        satirOku(tampon, (int)sizeof tampon);
        for (char *p = tampon; *p != '\0'; p++)
            *p = (*p == ',') ? '.' : *p;

        char *son;
        errno = 0;
        double v = strtod(tampon, &son);
        if (son != tampon && *son == '\0' && errno == 0 && isfinite(v)) {
            *deger = v;
            return;
        }
        puts("  [UYARI] Geçerli bir sayı girilmedi, tekrar deneyin.");
    }
}

/* İşaretli değer (sıcaklık, ΔT, Q): olduğu gibi alınır. */
static void okuSerbest(const char *soru, double *d)
{
    sayiOku(soru, d);
}

/* Negatif olamayan büyüklük: negatifse ?: ile mutlak değere çevrilir. */
static void okuNegatifsiz(const char *soru, double *d)
{
    sayiOku(soru, d);
    int negatifti = (*d < 0.0);
    *d = (*d < 0.0) ? -*d : *d;
    printf("%s", negatifti ? "  [BİLGİ] Negatif değer girildi, mutlak değeri alındı.\n" : "");
}

/* Negatif olamayan VE sıfır olamayan büyüklük (bölen): sıfırsa yeniden ister. */
static void okuPozitif(const char *soru, double *d, const char *uyari)
{
    for (;;) {
        okuNegatifsiz(soru, d);
        if (*d != 0.0) return;
        printf("  [UYARI] %s\n", uyari);
    }
}

/* ------------------------------------------------------------------ */
/*  Girdi fonksiyonları: g dizisine değerleri pointer ile yazar        */
/* ------------------------------------------------------------------ */
static void girdi1(double *g)   /* m, ΔT */
{
    okuNegatifsiz("Cismin kütlesi m (kg)             : ", g + 0);
    okuSerbest   ("Sıcaklık değişimi ΔT (°C)         : ", g + 1);
}

static void girdi2(double *g)   /* Q, m */
{
    okuSerbest("Cisme verilen ısı Q (J)            : ", g + 0);
    okuPozitif("Cismin kütlesi m (kg)              : ", g + 1,
               "Kütle sıfır olamaz (ΔT = Q / (m·c) tanımsız). Tekrar girin.");
}

static void girdi3(double *g)   /* V */
{
    okuNegatifsiz("Numunenin hacmi V (m³)            : ", g + 0);
}

static void girdi4(double *g)   /* V */
{
    okuNegatifsiz("Numunenin hacmi V (m³)            : ", g + 0);
}

static void girdi5(double *g)   /* L0, ΔT */
{
    okuNegatifsiz("Çubuğun ilk boyu L0 (m)           : ", g + 0);
    okuSerbest   ("Sıcaklık değişimi ΔT (°C)         : ", g + 1);
}

static void girdi6(double *g)   /* V0, ΔT */
{
    okuNegatifsiz("Cismin ilk hacmi V0 (m³)          : ", g + 0);
    okuSerbest   ("Sıcaklık değişimi ΔT (°C)         : ", g + 1);
}

static void girdi7(double *g)   /* A, d, T1, T2 */
{
    okuNegatifsiz("Levhanın alanı A (m²)             : ", g + 0);
    okuPozitif   ("Levhanın kalınlığı d (m)          : ", g + 1,
                  "Kalınlık sıfır olamaz (P = k·A·ΔT / d tanımsız). Tekrar girin.");
    okuSerbest   ("Sıcak taraf sıcaklığı T1 (°C)     : ", g + 2);
    okuSerbest   ("Soğuk taraf sıcaklığı T2 (°C)     : ", g + 3);
}

static void girdi8(double *g)   /* m, ΔT (>= 0), P */
{
    okuNegatifsiz("Cismin kütlesi m (kg)             : ", g + 0);
    for (;;) {
        okuSerbest("İstenen sıcaklık artışı ΔT (°C)  : ", g + 1);
        if (*(g + 1) >= 0.0) break;
        puts("  [UYARI] Isıtıcı soğutma yapamaz; ΔT negatif olamaz. Tekrar girin.");
    }
    okuPozitif   ("Isıtıcı gücü P (W)                : ", g + 2,
                  "Güç sıfır olamaz (t = m·c·ΔT / P tanımsız). Tekrar girin.");
}

static void girdi9(double *g)   /* m1, T1, m2, T2 */
{
    okuNegatifsiz("Malzeme parçasının kütlesi m1 (kg): ", g + 0);
    okuSerbest   ("Malzeme parçasının sıcaklığı T1 (°C): ", g + 1);
    okuNegatifsiz("Suyun kütlesi m2 (kg)             : ", g + 2);
    okuSerbest   ("Suyun sıcaklığı T2 (°C)           : ", g + 3);
    while (*(g + 0) == 0.0 && *(g + 2) == 0.0) {
        puts("  [UYARI] m1 ve m2 birlikte sıfır olamaz (payda sıfır). İki kütleyi tekrar girin.");
        okuNegatifsiz("Malzeme parçasının kütlesi m1 (kg): ", g + 0);
        okuNegatifsiz("Suyun kütlesi m2 (kg)             : ", g + 2);
    }
}

/* ------------------------------------------------------------------ */
/*  Hesap fonksiyonları: 8 malzeme için sonuc dizisini doldurur        */
/* ------------------------------------------------------------------ */
static void deney1(const double *g, const double *c, const double *rho,
                   const double *alfa, const double *k, double *sonuc)
{
    (void)rho; (void)alfa; (void)k;
    const double m = *(g + 0), dT = *(g + 1);
    for (int i = 0; i < MALZEME_SAYISI; i++)
        *(sonuc + i) = m * *(c + i) * dT;                       /* Q = m·c·ΔT */
}

static void deney2(const double *g, const double *c, const double *rho,
                   const double *alfa, const double *k, double *sonuc)
{
    (void)rho; (void)alfa; (void)k;
    const double Q = *(g + 0), m = *(g + 1);
    for (int i = 0; i < MALZEME_SAYISI; i++)
        *(sonuc + i) = Q / (m * *(c + i));                      /* ΔT = Q / (m·c) */
}

static void deney3(const double *g, const double *c, const double *rho,
                   const double *alfa, const double *k, double *sonuc)
{
    (void)c; (void)alfa; (void)k;
    const double V = *(g + 0);
    for (int i = 0; i < MALZEME_SAYISI; i++)
        *(sonuc + i) = *(rho + i) * V;                          /* m = ρ·V */
}

static void deney4(const double *g, const double *c, const double *rho,
                   const double *alfa, const double *k, double *sonuc)
{
    (void)alfa; (void)k;
    const double V = *(g + 0);
    for (int i = 0; i < MALZEME_SAYISI; i++) {
        double kutle = *(rho + i) * V;                          /* önce kütle */
        *(sonuc + i) = kutle * *(c + i);                        /* C = ρ·V·c */
    }
}

static void deney5(const double *g, const double *c, const double *rho,
                   const double *alfa, const double *k, double *sonuc)
{
    (void)c; (void)rho; (void)k;
    const double L0 = *(g + 0), dT = *(g + 1);
    for (int i = 0; i < MALZEME_SAYISI; i++)
        *(sonuc + i) = L0 * *(alfa + i) * dT * 1000.0;          /* ΔL = L0·α·ΔT, mm */
}

static void deney6(const double *g, const double *c, const double *rho,
                   const double *alfa, const double *k, double *sonuc)
{
    (void)c; (void)rho; (void)k;
    const double V0 = *(g + 0), dT = *(g + 1);
    for (int i = 0; i < MALZEME_SAYISI; i++)
        *(sonuc + i) = V0 * (3.0 * *(alfa + i)) * dT * 1.0e6;   /* ΔV = V0·3α·ΔT, cm³ */
}

static void deney7(const double *g, const double *c, const double *rho,
                   const double *alfa, const double *k, double *sonuc)
{
    (void)c; (void)rho; (void)alfa;
    const double A = *(g + 0), d = *(g + 1), T1 = *(g + 2), T2 = *(g + 3);
    for (int i = 0; i < MALZEME_SAYISI; i++)
        *(sonuc + i) = *(k + i) * A * (T1 - T2) / d;            /* P = k·A·(T1-T2)/d */
}

static void deney8(const double *g, const double *c, const double *rho,
                   const double *alfa, const double *k, double *sonuc)
{
    (void)rho; (void)alfa; (void)k;
    const double m = *(g + 0), dT = *(g + 1), P = *(g + 2);
    for (int i = 0; i < MALZEME_SAYISI; i++)
        *(sonuc + i) = m * *(c + i) * dT / P;                   /* t = m·c·ΔT / P */
}

static void deney9(const double *g, const double *c, const double *rho,
                   const double *alfa, const double *k, double *sonuc)
{
    (void)rho; (void)alfa; (void)k;
    const double m1 = *(g + 0), T1 = *(g + 1), m2 = *(g + 2), T2 = *(g + 3);
    for (int i = 0; i < MALZEME_SAYISI; i++) {
        double ci = *(c + i);
        *(sonuc + i) = (m1 * ci * T1 + m2 * C_SU * T2) / (m1 * ci + m2 * C_SU);
    }
}

/* ------------------------------------------------------------------ */
/*  En yüksek / en düşük (işaretli karşılaştırma, eşitlikte küçük indis) */
/* ------------------------------------------------------------------ */
void enBuyukEnKucuk(const double *sonuclar, int n, int *maxIndis, int *minIndis)
{
    *maxIndis = 0;
    *minIndis = 0;
    for (int i = 1; i < n; i++) {
        if (*(sonuclar + i) > *(sonuclar + *maxIndis)) *maxIndis = i;   /* katı > : eşitte indis küçük kalır */
        if (*(sonuclar + i) < *(sonuclar + *minIndis)) *minIndis = i;
    }
}

/* ------------------------------------------------------------------ */
/*  Çıktı yardımcıları                                                 */
/* ------------------------------------------------------------------ */

/* UTF-8 farkında hizalama: printf("%-10s") bayt sayar, Türkçe harfler kaydırır. */
static void adYaz(const char *ad, int genislik)
{
    int uzunluk = 0;
    for (const char *p = ad; *p != '\0'; p++)
        uzunluk += (((unsigned char)*p & 0xC0) != 0x80);        /* devam baytlarını sayma */
    fputs(ad, stdout);
    for (int i = uzunluk; i < genislik; i++) putchar(' ');
}

static void cizgi(char ch, int n)
{
    for (int i = 0; i < n; i++) putchar(ch);
    putchar('\n');
}

static void baslikYaz(int d, const double *g)
{
    printf("Deney %d : %s (", d + 1, *(deneyAdlari + d));
    switch (d) {
    case 0: printf("m = %.2f kg, ΔT = %.2f °C", *(g + 0), *(g + 1)); break;
    case 1: printf("Q = %.2f J, m = %.2f kg", *(g + 0), *(g + 1)); break;
    case 2: printf("V = %.6f m³", *(g + 0)); break;
    case 3: printf("V = %.6f m³", *(g + 0)); break;
    case 4: printf("L0 = %.2f m, ΔT = %.2f °C", *(g + 0), *(g + 1)); break;
    case 5: printf("V0 = %.6f m³, ΔT = %.2f °C", *(g + 0), *(g + 1)); break;
    case 6: printf("A = %.2f m², d = %.4f m, T1 = %.2f °C, T2 = %.2f °C",
                   *(g + 0), *(g + 1), *(g + 2), *(g + 3)); break;
    case 7: printf("m = %.2f kg, ΔT = %.2f °C, P = %.2f W", *(g + 0), *(g + 1), *(g + 2)); break;
    case 8: printf("m1 = %.2f kg, T1 = %.2f °C, m2 = %.2f kg, T2 = %.2f °C",
                   *(g + 0), *(g + 1), *(g + 2), *(g + 3)); break;
    default: break;
    }
    puts(")");
}

/* Satır sonuna eklenen kısa fiziksel yorum. */
static const char *yorum(int d, double v)
{
    switch (d) {
    case 0: return v < 0.0 ? "  (cisim ısı verdi)" : v > 0.0 ? "  (cisim ısı aldı)" : "  (ısı alışverişi yok)";
    case 1: return v < 0.0 ? "  (cisim soğur)"    : v > 0.0 ? "  (cisim ısınır)"   : "  (sıcaklık değişmez)";
    case 4: return v < 0.0 ? "  (çubuk kısalır)"  : v > 0.0 ? "  (çubuk uzar)"     : "";
    case 5: return v < 0.0 ? "  (hacim küçülür)"  : v > 0.0 ? "  (hacim büyür)"    : "";
    case 6: return v < 0.0 ? "  (ısı akışı ters yönde)" : v == 0.0 ? "  (ısı akışı yok)" : "";
    default: return "";
    }
}

static void satirYaz(int d, const double *g, const char *ad, double v)
{
    adYaz(ad, 10);
    printf(" : %s = %.2f %s", *(semboller + d), v, *(birimler + d));

    if (d == 4) {                                   /* Deney 5: son boy 6 basamak */
        printf(", L = %.6f m", *(g + 0) + v / 1000.0);
    } else if (d == 7 && v < 1.0e15) {              /* Deney 8: dakika : saniye */
        long long toplam = (long long)(v + 0.5);
        printf("  [%lld dk : %02lld sn]", toplam / 60, toplam % 60);
    }
    puts(yorum(d, v));
}

static void dengeYorumu(const double *g)
{
    const double T1 = *(g + 1), T2 = *(g + 3);
    if (T1 > T2)      puts("Yorum    : malzeme ısı verdi, su ısı aldı.");
    else if (T1 < T2) puts("Yorum    : malzeme ısı aldı, su ısı verdi.");
    else              puts("Yorum    : ısı alışverişi olmadı.");
}

/* ------------------------------------------------------------------ */
/*  Bir deneyin tüm akışı: girdi -> calloc -> hesap -> yazdır -> free  */
/* ------------------------------------------------------------------ */
static void deneyCalistir(int d, const char *muhendis, const char *sicil,
                          const char *const *malzemeler, const double *c, const double *rho,
                          const double *alfa, const double *k)
{
    static const GirdiFn girdiFonk[DENEY_SAYISI] = {
        girdi1, girdi2, girdi3, girdi4, girdi5, girdi6, girdi7, girdi8, girdi9
    };
    static const HesapFn hesapFonk[DENEY_SAYISI] = {
        deney1, deney2, deney3, deney4, deney5, deney6, deney7, deney8, deney9
    };

    double g[4] = {0.0, 0.0, 0.0, 0.0};

    printf("\n--- Deney %d : %s ---\n", d + 1, *(deneyAdlari + d));
    (*(girdiFonk + d))(g);                                      /* değerleri al */

    double *sonuclar = (double *)calloc(MALZEME_SAYISI, sizeof(double));
    if (sonuclar == NULL) {
        puts("[HATA] Bellek ayrılamadı (calloc NULL döndü). Deney iptal edildi.");
        return;
    }

    (*(hesapFonk + d))(g, c, rho, alfa, k, sonuclar);           /* önce diziye yaz */

    putchar('\n');
    puts("========== DENEY TUTANAĞI ==========");
    adYaz("Mühendis", 8); printf(" : %s\n", muhendis);
    adYaz("Sicil No", 8); printf(" : %s\n", sicil);
    baslikYaz(d, g);
    cizgi('-', 36);
    for (int i = 0; i < MALZEME_SAYISI; i++)
        satirYaz(d, g, *(malzemeler + i), *(sonuclar + i));
    cizgi('-', 36);

    int enBuyuk, enKucuk;
    enBuyukEnKucuk(sonuclar, MALZEME_SAYISI, &enBuyuk, &enKucuk);
    adYaz("En yüksek", 9);
    printf(" : %s (%.2f %s)\n", *(malzemeler + enBuyuk), *(sonuclar + enBuyuk), *(birimler + d));
    adYaz("En düşük", 9);
    printf(" : %s (%.2f %s)\n", *(malzemeler + enKucuk), *(sonuclar + enKucuk), *(birimler + d));
    if (d == 8) dengeYorumu(g);
    cizgi('=', 36);

    free(sonuclar);                                             /* yazdırma bitti, serbest bırak */
    sonuclar = NULL;

    gToplam++;
    *(gSayac + d) += 1;
}

/* ------------------------------------------------------------------ */
/*  Menü                                                               */
/* ------------------------------------------------------------------ */
static void menuYaz(void)
{
    puts("\n========== DENEY MENÜSÜ ==========");
    for (int i = 0; i < DENEY_SAYISI; i++)
        printf(" %d. %s Deneyi\n", i + 1, *(deneyAdlari + i));
    puts(" 0. Çıkış");
    cizgi('=', 36);
}

static int menuSecimi(void)
{
    char t[64];
    for (;;) {
        printf("Seçiminiz (0-%d): ", DENEY_SAYISI);
        satirOku(t, (int)sizeof t);
        char *son;
        errno = 0;
        long s = strtol(t, &son, 10);
        if (son != t && *son == '\0' && errno == 0 && s >= 0 && s <= DENEY_SAYISI)
            return (int)s;
        printf("  [UYARI] \"%s\" menüde yok. 0 ile %d arasında bir sayı girin.\n", t, DENEY_SAYISI);
    }
}

/* ------------------------------------------------------------------ */
/*  Mühendis bilgisi                                                   */
/* ------------------------------------------------------------------ */
static void muhendisBilgisiAl(char *ad, int adBoyu, char *sicil, int sicilBoyu)
{
    for (;;) {
        printf("Mühendisin adı soyadı : ");
        satirOku(ad, adBoyu);
        if (*ad != '\0') break;
        puts("  [UYARI] Ad boş bırakılamaz.");
    }
    for (;;) {
        printf("Laboratuvar sicil no  : ");
        satirOku(sicil, sicilBoyu);
        int gecerli = (*sicil != '\0');
        for (const char *p = sicil; *p != '\0'; p++)
            gecerli = gecerli && isdigit((unsigned char)*p);
        if (gecerli) break;
        puts("  [UYARI] Sicil numarası yalnızca rakamlardan oluşmalıdır.");
    }
}

/* ------------------------------------------------------------------ */
int main(void)
{
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif

    /* Bölüm 2.0: paralel diziler, tüm dizilerde 0 = Alüminyum, 7 = Cam */
    const char *malzemeler[8] = {
        "Alüminyum", "Bakır", "Demir", "Gümüş", "Altın", "Kurşun", "Titanyum", "Cam"
    };
    const double ozgulIsi[8]       = {900, 385, 450, 235, 129, 128, 523, 840};
    const double ozkutle[8]        = {2700, 8960, 7870, 10490, 19300, 11340, 4510, 2500};
    const double boyUzamaKats[8]   = {23e-6, 17e-6, 12e-6, 19e-6, 14e-6, 29e-6, 8.6e-6, 9e-6};
    const double isiIletkenligi[8] = {237, 401, 80, 429, 318, 35, 22, 1.0};

    char muhendis[80], sicil[32];

    puts("==========================================");
    puts("   ISIL DENEY SİMÜLASYONU - MALZEME LAB.  ");
    puts("==========================================");
    muhendisBilgisiAl(muhendis, (int)sizeof muhendis, sicil, (int)sizeof sicil);

    for (;;) {
        menuYaz();
        int secim = menuSecimi();
        if (secim == 0) break;
        deneyCalistir(secim - 1, muhendis, sicil, malzemeler,
                      ozgulIsi, ozkutle, boyUzamaKats, isiIletkenligi);
    }

    oturumuBitir();
    return 0;
}
