/*
 * BLM209 Programlama Lab. I - Proje 1
 * Teknisyen Gorevlendirme Simulasyonu
 *
 * Derleme : gcc -Wall -Wextra -o teknisyen teknisyen.c
 * Calistir: ./teknisyen
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <ctype.h>

#define MAX_GOREV          5000
#define TEKNISYEN_SAYISI   4
#define SATIR_BOYUTU       512
#define LIMIT_ZAMAN        1000000L
#define SAYFA_BOYUTU       20
#define GECIS_SURESI       1      /* konum degisim maliyeti (birim) */

/* ------------------------------------------------------------------ */
/*  Tipler                                                             */
/* ------------------------------------------------------------------ */
typedef enum {
    Henuz_Gelmedi,
    Bekliyor,
    Devam_Ediyor,
    Tamamlandi,
} gorevDurumu;

typedef enum {
    Mesgul,
    Bos,
    Geciste,
} teknisyenDurumu;

typedef enum {
    Alg_shortesJob,
    Alg_Priority,
    Alg_RoundRobin,
    Alg_Kendi,
} Alg_Tipleri;

typedef struct {
    int ID;
    int GELIS_ZAMANI;
    int SURE;
    int ONCELIK;
    int KALAN_SURE;
    char GOREV_TURU[40];
    char KONUM[20];
    gorevDurumu DURUM;
    int ILK_BASLAMA_ZAMANI;   /* ilk atandigi an, yoksa -1        */
    int BITIS_ZAMANI;         /* tamamlanmadiysa -1               */
    int GUNCEL_TEKNISYEN;     /* 0..3 (T1..T4), yoksa -1          */
    int SON_TEKNISYEN_ID;     /* en son calistiran T numarasi     */
} Gorevler;

typedef struct {
    teknisyenDurumu DURUMT;
    int IDT;                  /* 1..4                              */
    int AKTIF_GOREV;          /* gorevler[] indeksi, yoksa -1      */
    char SON_KONUM[20];       /* hic gorev yapmadiysa ""           */
    int TOPLAM_CALISMA_SURESI;
    int QUANTUM_KALAN_SURE;   /* sadece Round Robin                */
    int GECIS_KALAN;          /* "Geciste" durumunda kalan birim   */
} Teknisyen;

typedef struct {
    Gorevler gorevler[MAX_GOREV];
    int gorevSayisi;
    Teknisyen tekn[TEKNISYEN_SAYISI];
    int zaman;
    Alg_Tipleri alg;
    int quantum;
    bool algSecildi;
    int tamamlanan;
    /* Round Robin ortak kuyrugu (dairesel dizi, gorevler[] indeksi tutar) */
    int kuyruk[MAX_GOREV + 1];
    int kBas, kSon, kAdet;
} Sistem;

static Sistem sistem;          /* buyuk oldugu icin statik alanda */
static bool girdiBitti = false;

/* ------------------------------------------------------------------ */
/*  Girdi yardimcilari (scanf yerine fgets: tampon sorunu yasanmaz)    */
/* ------------------------------------------------------------------ */
static bool satirOku(const char *mesaj, char *buf, size_t n) {
    printf("%s", mesaj);
    fflush(stdout);
    if (fgets(buf, (int)n, stdin) == NULL) {
        girdiBitti = true;
        return false;
    }
    if (strchr(buf, '\n') == NULL) {           /* satir tampondan tasti */
        int c;
        while ((c = getchar()) != '\n' && c != EOF) { }
    }
    buf[strcspn(buf, "\r\n")] = '\0';
    return true;
}

static bool tamSayiCevir(const char *s, long *out) {
    char *son;
    if (s == NULL || *s == '\0') return false;
    long v = strtol(s, &son, 10);
    if (*son != '\0' || son == s) return false;
    *out = v;
    return true;
}

/* Gecerli tam sayi girilene kadar sorar. Girdi biterse false doner. */
static bool tamSayiAl(const char *mesaj, long *deger) {
    char buf[64];
    while (true) {
        if (!satirOku(mesaj, buf, sizeof buf)) return false;
        if (tamSayiCevir(buf, deger)) return true;
        printf("Gecersiz giris, lutfen bir tam sayi giriniz.\n");
    }
}

static void bekle(void) {
    char buf[16];
    satirOku("\nDevam etmek icin Enter'a basiniz...", buf, sizeof buf);
}

/* ------------------------------------------------------------------ */
/*  Metin donusumleri                                                  */
/* ------------------------------------------------------------------ */
static const char *gorevDurumAdi(gorevDurumu d) {
    switch (d) {
        case Henuz_Gelmedi: return "Henuz gelmedi";
        case Bekliyor:      return "Bekliyor";
        case Devam_Ediyor:  return "Devam ediyor";
        case Tamamlandi:    return "Tamamlandi";
    }
    return "?";
}

static const char *teknisyenDurumAdi(teknisyenDurumu d) {
    switch (d) {
        case Mesgul:  return "Mesgul";
        case Bos:     return "Bos";
        case Geciste: return "Geciste";
    }
    return "?";
}

static const char *algoritmaAdi(Alg_Tipleri a) {
    switch (a) {
        case Alg_shortesJob: return "Shortest Job";
        case Alg_Priority:   return "Priority";
        case Alg_RoundRobin: return "Round Robin";
        case Alg_Kendi:      return "Kendi Algoritmam (Konum Duyarli)";
    }
    return "?";
}

/* ------------------------------------------------------------------ */
/*  Dosya okuma ve dogrulama                                           */
/* ------------------------------------------------------------------ */
static bool konumGecerli(const char *k) {
    return strcmp(k, "LAB_A") == 0 || strcmp(k, "LAB_B") == 0 ||
           strcmp(k, "DERSLIK_1") == 0 || strcmp(k, "DERSLIK_2") == 0 ||
           strcmp(k, "DERSLIK_3") == 0;
}

static int idKarsilastir(const void *a, const void *b) {
    const Gorevler *x = a, *y = b;
    return (x->ID > y->ID) - (x->ID < y->ID);
}

static void satirHatasi(int satirNo, const char *neden) {
    printf("Satir %d reddedildi: %s\n", satirNo, neden);
}

/* Basarili ise gecerli gorev sayisini, dosya acilamazsa -1 dondurur. */
static int DosyaOku(const char *yol, Sistem *s) {
    FILE *f = fopen(yol, "r");
    if (f == NULL) {
        printf("Hata: '%s' dosyasi acilamadi.\n", yol);
        return -1;
    }
    s->gorevSayisi = 0;
    int satirNo = 0, reddedilen = 0;
    char satir[SATIR_BOYUTU];

    while (fgets(satir, sizeof satir, f) != NULL) {
        satirNo++;
        bool uzun = (strchr(satir, '\n') == NULL && !feof(f));
        if (uzun) {                           /* satirin kalanini at */
            int c;
            while ((c = fgetc(f)) != '\n' && c != EOF) { }
        }
        char *p = satir;
        while (*p && isspace((unsigned char)*p)) p++;
        if (*p == '\0' || *p == '#') continue;      /* bos / aciklama */
        if (uzun) { satirHatasi(satirNo, "satir cok uzun"); reddedilen++; continue; }

        char *tok[8];
        int n = 0;
        for (char *t = strtok(p, " \t\r\n"); t != NULL; t = strtok(NULL, " \t\r\n")) {
            if (n < 8) tok[n] = t;
            n++;
        }
        if (n < 6) { satirHatasi(satirNo, "eksik alan (6 alan gerekli)"); reddedilen++; continue; }
        if (n > 6) { satirHatasi(satirNo, "fazla alan (6 alan gerekli)");  reddedilen++; continue; }

        long id, gelis, sure, onc;
        if (!tamSayiCevir(tok[0], &id) || id <= 0 || id > 1000000000L)
            { satirHatasi(satirNo, "ID pozitif bir tam sayi olmali"); reddedilen++; continue; }
        if (!tamSayiCevir(tok[1], &gelis) || gelis < 0 || gelis > 1000000L)
            { satirHatasi(satirNo, "GELIS_ZAMANI sifir veya buyuk tam sayi olmali"); reddedilen++; continue; }
        if (!tamSayiCevir(tok[2], &sure) || sure <= 0 || sure > 1000000L)
            { satirHatasi(satirNo, "SURE sifirdan buyuk tam sayi olmali"); reddedilen++; continue; }
        if (!tamSayiCevir(tok[3], &onc) || onc < 1 || onc > 5)
            { satirHatasi(satirNo, "ONCELIK 1-5 arasinda olmali"); reddedilen++; continue; }
        if (strlen(tok[4]) > 39)
            { satirHatasi(satirNo, "GOREV_TURU en fazla 39 karakter olmali"); reddedilen++; continue; }
        if (!konumGecerli(tok[5]))
            { satirHatasi(satirNo, "gecersiz KONUM"); reddedilen++; continue; }

        bool tekrar = false;
        for (int i = 0; i < s->gorevSayisi; i++)
            if (s->gorevler[i].ID == (int)id) { tekrar = true; break; }
        if (tekrar) { satirHatasi(satirNo, "yinelenen ID (ilk kayit korunuyor)"); reddedilen++; continue; }

        if (s->gorevSayisi >= MAX_GOREV) {
            printf("Satir %d: Uyari: kapasite (%d gorev) doldu, kalan satirlar okunmadi.\n", satirNo, MAX_GOREV);
            break;
        }

        Gorevler *g = &s->gorevler[s->gorevSayisi++];
        g->ID = (int)id;
        g->GELIS_ZAMANI = (int)gelis;
        g->SURE = (int)sure;
        g->ONCELIK = (int)onc;
        strcpy(g->GOREV_TURU, tok[4]);
        strcpy(g->KONUM, tok[5]);
    }
    fclose(f);

    qsort(s->gorevler, (size_t)s->gorevSayisi, sizeof(Gorevler), idKarsilastir);
    printf("Toplam okunan gecerli gorev sayisi: %d (reddedilen satir: %d)\n",
           s->gorevSayisi, reddedilen);
    return s->gorevSayisi;
}

/* ------------------------------------------------------------------ */
/*  Simulasyon cekirdegi                                               */
/* ------------------------------------------------------------------ */
static void kuyrukEkle(Sistem *s, int gi) {
    s->kuyruk[s->kSon] = gi;
    s->kSon = (s->kSon + 1) % (MAX_GOREV + 1);
    s->kAdet++;
}

static int kuyrukCikar(Sistem *s) {
    if (s->kAdet == 0) return -1;
    int gi = s->kuyruk[s->kBas];
    s->kBas = (s->kBas + 1) % (MAX_GOREV + 1);
    s->kAdet--;
    return gi;
}

/* Gorevleri "henuz gelmedi" haline getirir (simulasyon baslamadan once). */
static void gorevleriBaslangicaAl(Sistem *s) {
    for (int i = 0; i < s->gorevSayisi; i++) {
        Gorevler *g = &s->gorevler[i];
        g->KALAN_SURE = g->SURE;
        g->DURUM = Henuz_Gelmedi;
        g->ILK_BASLAMA_ZAMANI = -1;
        g->BITIS_ZAMANI = -1;
        g->GUNCEL_TEKNISYEN = -1;
        g->SON_TEKNISYEN_ID = -1;
    }
    for (int t = 0; t < TEKNISYEN_SAYISI; t++) {
        Teknisyen *k = &s->tekn[t];
        k->DURUMT = Bos;
        k->IDT = t + 1;
        k->AKTIF_GOREV = -1;
        k->SON_KONUM[0] = '\0';
        k->TOPLAM_CALISMA_SURESI = 0;
        k->QUANTUM_KALAN_SURE = 0;
        k->GECIS_KALAN = 0;
    }
    s->zaman = 0;
    s->tamamlanan = 0;
    s->kBas = s->kSon = s->kAdet = 0;
}

/* a gorevi, b gorevinden once secilmeli mi? (tum tie-break kurallari burada) */
static bool oncemi(const Gorevler *a, const Gorevler *b, Alg_Tipleri alg) {
    if (alg == Alg_shortesJob) {
        if (a->SURE != b->SURE) return a->SURE < b->SURE;
    } else if (alg == Alg_Priority) {
        if (a->ONCELIK != b->ONCELIK) return a->ONCELIK < b->ONCELIK;
    } else if (alg == Alg_Kendi) {
        if (a->SURE != b->SURE) return a->SURE > b->SURE;   /* uzun is once (LPT) */
    }
    if (a->GELIS_ZAMANI != b->GELIS_ZAMANI) return a->GELIS_ZAMANI < b->GELIS_ZAMANI;
    return a->ID < b->ID;
}

/* Bekleyen gorevler arasindan en iyisinin indeksi. konum != NULL ise sadece
   o konumdaki gorevler dikkate alinir. Yoksa -1. */
static int gorevSec(Sistem *s, Alg_Tipleri alg, const char *konum) {
    int secili = -1;
    for (int i = 0; i < s->gorevSayisi; i++) {
        Gorevler *g = &s->gorevler[i];
        if (g->DURUM != Bekliyor) continue;
        if (konum != NULL && strcmp(g->KONUM, konum) != 0) continue;
        if (secili == -1 || oncemi(g, &s->gorevler[secili], alg)) secili = i;
    }
    return secili;
}

/* Gorevi teknisyene atar; konum farkliysa teknisyen 1 birim "Geciste" olur. */
static void ata(Sistem *s, int t, int gi) {
    Gorevler *g = &s->gorevler[gi];
    Teknisyen *k = &s->tekn[t];

    g->DURUM = Devam_Ediyor;
    g->GUNCEL_TEKNISYEN = t;
    g->SON_TEKNISYEN_ID = t + 1;
    if (g->ILK_BASLAMA_ZAMANI < 0) g->ILK_BASLAMA_ZAMANI = s->zaman;

    k->AKTIF_GOREV = gi;
    k->QUANTUM_KALAN_SURE = (s->alg == Alg_RoundRobin) ? s->quantum : 0;

    bool gecis = (k->SON_KONUM[0] != '\0') && strcmp(k->SON_KONUM, g->KONUM) != 0;
    strcpy(k->SON_KONUM, g->KONUM);
    if (gecis) {
        k->DURUMT = Geciste;
        k->GECIS_KALAN = GECIS_SURESI;
    } else {
        k->DURUMT = Mesgul;
        k->GECIS_KALAN = 0;
    }
}

static void atamalariYap(Sistem *s) {
    if (s->alg == Alg_RoundRobin) {
        for (int t = 0; t < TEKNISYEN_SAYISI; t++) {
            if (s->tekn[t].DURUMT != Bos) continue;
            int gi = kuyrukCikar(s);
            if (gi == -1) break;
            ata(s, t, gi);
        }
    } else if (s->alg == Alg_Kendi) {
        /* 1. tur: bos teknisyene kendi bulundugu konumdaki en uzun isi ver
                   (gecis maliyeti yok).
           2. tur: hala bos olanlara, genel olarak en uzun isi ver.       */
        for (int t = 0; t < TEKNISYEN_SAYISI; t++) {
            Teknisyen *k = &s->tekn[t];
            if (k->DURUMT != Bos || k->SON_KONUM[0] == '\0') continue;
            int gi = gorevSec(s, Alg_Kendi, k->SON_KONUM);
            if (gi != -1) ata(s, t, gi);
        }
        for (int t = 0; t < TEKNISYEN_SAYISI; t++) {
            if (s->tekn[t].DURUMT != Bos) continue;
            int gi = gorevSec(s, Alg_Kendi, NULL);
            if (gi == -1) break;
            ata(s, t, gi);
        }
    } else {                      /* Shortest Job ve Priority */
        for (int t = 0; t < TEKNISYEN_SAYISI; t++) {
            if (s->tekn[t].DURUMT != Bos) continue;
            int gi = gorevSec(s, s->alg, NULL);
            if (gi == -1) break;
            ata(s, t, gi);
        }
    }
}

/* Geliş zamani su an olan gorevleri "Bekliyor" yapar (dizi ID sirali oldugu
   icin RR kuyruguna zaten kucuk ID sirasiyla eklenir). */
static void gelisleriIsle(Sistem *s) {
    for (int i = 0; i < s->gorevSayisi; i++) {
        Gorevler *g = &s->gorevler[i];
        if (g->DURUM == Henuz_Gelmedi && g->GELIS_ZAMANI == s->zaman) {
            g->DURUM = Bekliyor;
            if (s->alg == Alg_RoundRobin) kuyrukEkle(s, i);
        }
    }
}

/* Zaman 0'a doner ve zaman 0 atamalarini yapar. */
static void sifirla(Sistem *s) {
    gorevleriBaslangicaAl(s);
    gelisleriIsle(s);
    atamalariYap(s);
}

/* Simulasyonu tam 1 birim ilerletir (sartnamedeki sira birebir uygulanir). */
static void birimIlerlet(Sistem *s) {
    /* 1) calisan teknisyenlerin ilerlemesi */
    for (int t = 0; t < TEKNISYEN_SAYISI; t++) {
        Teknisyen *k = &s->tekn[t];
        if (k->DURUMT == Mesgul) {
            s->gorevler[k->AKTIF_GOREV].KALAN_SURE--;
            k->TOPLAM_CALISMA_SURESI++;
            if (s->alg == Alg_RoundRobin) k->QUANTUM_KALAN_SURE--;
        } else if (k->DURUMT == Geciste) {      /* gorev ve quantum ilerlemez */
            k->GECIS_KALAN--;
            if (k->GECIS_KALAN <= 0) k->DURUMT = Mesgul;
        }
    }
    /* 2) saat */
    s->zaman++;

    /* 3) biten gorevler */
    for (int t = 0; t < TEKNISYEN_SAYISI; t++) {
        Teknisyen *k = &s->tekn[t];
        if (k->DURUMT == Mesgul && s->gorevler[k->AKTIF_GOREV].KALAN_SURE == 0) {
            Gorevler *g = &s->gorevler[k->AKTIF_GOREV];
            g->DURUM = Tamamlandi;
            g->BITIS_ZAMANI = s->zaman;
            g->GUNCEL_TEKNISYEN = -1;
            k->DURUMT = Bos;
            k->AKTIF_GOREV = -1;
            k->QUANTUM_KALAN_SURE = 0;
            s->tamamlanan++;
        }
    }
    /* 4) Round Robin: dilimi dolan ama bitmeyen gorevler teknisyenden ayrilir */
    int ayrilan[TEKNISYEN_SAYISI], ayrilanSayisi = 0;
    if (s->alg == Alg_RoundRobin) {
        for (int t = 0; t < TEKNISYEN_SAYISI; t++) {
            Teknisyen *k = &s->tekn[t];
            if (k->DURUMT == Mesgul && k->QUANTUM_KALAN_SURE == 0) {
                Gorevler *g = &s->gorevler[k->AKTIF_GOREV];
                g->DURUM = Bekliyor;
                g->GUNCEL_TEKNISYEN = -1;
                ayrilan[ayrilanSayisi++] = k->AKTIF_GOREV;
                k->DURUMT = Bos;
                k->AKTIF_GOREV = -1;
            }
        }
    }
    /* 5) yeni gelisler (RR: kucuk ID sirasiyla kuyruga) */
    gelisleriIsle(s);
    /* 6) RR: quantum'u dolanlar teknisyen numarasi sirasiyla kuyruk sonuna */
    for (int i = 0; i < ayrilanSayisi; i++) kuyrukEkle(s, ayrilan[i]);
    /* 7) bos teknisyenlere atama */
    atamalariYap(s);
}

/* Hedef zamana kadar ilerletir. Tum isler bittiyse durum degismez, saat
   dogrudan atlatilir. */
static void zamanaGit(Sistem *s, int hedef) {
    while (s->zaman < hedef) {
        if (s->tamamlanan == s->gorevSayisi) { s->zaman = hedef; break; }
        birimIlerlet(s);
    }
}

/* ------------------------------------------------------------------ */
/*  Istatistikler                                                      */
/* ------------------------------------------------------------------ */
typedef struct {
    int tamamlanan;
    int makespan;            /* -1: tum isler bitmedi */
    double ortBekleme;       /* tamamlanan yoksa < 0 */
    double ortSistemde;
    double genelKullanim;    /* zaman 0 ise < 0 */
} Istatistik;

static Istatistik istatistikHesapla(const Sistem *s) {
    Istatistik r;
    long bekleme = 0, sistemde = 0;
    int enGec = 0;
    r.tamamlanan = 0;
    for (int i = 0; i < s->gorevSayisi; i++) {
        const Gorevler *g = &s->gorevler[i];
        if (g->DURUM != Tamamlandi) continue;
        r.tamamlanan++;
        bekleme  += g->BITIS_ZAMANI - g->GELIS_ZAMANI - g->SURE;
        sistemde += g->BITIS_ZAMANI - g->GELIS_ZAMANI;
        if (g->BITIS_ZAMANI > enGec) enGec = g->BITIS_ZAMANI;
    }
    r.makespan = (s->gorevSayisi > 0 && r.tamamlanan == s->gorevSayisi) ? enGec : -1;
    r.ortBekleme = r.tamamlanan ? (double)bekleme / r.tamamlanan : -1.0;
    r.ortSistemde = r.tamamlanan ? (double)sistemde / r.tamamlanan : -1.0;
    long toplamCalisma = 0;
    for (int t = 0; t < TEKNISYEN_SAYISI; t++) toplamCalisma += s->tekn[t].TOPLAM_CALISMA_SURESI;
    r.genelKullanim = s->zaman > 0
        ? 100.0 * (double)toplamCalisma / (TEKNISYEN_SAYISI * (double)s->zaman) : -1.0;
    return r;
}

static void istatistikleriGoster(const Sistem *s) {
    int say[4] = {0, 0, 0, 0};
    for (int i = 0; i < s->gorevSayisi; i++) say[s->gorevler[i].DURUM]++;
    Istatistik r = istatistikHesapla(s);

    printf("\n===== ISTATISTIKLER (Zaman: %d, Algoritma: %s) =====\n", s->zaman, algoritmaAdi(s->alg));
    printf("Toplam gorev        : %d\n", s->gorevSayisi);
    printf("Henuz gelmedi       : %d\n", say[Henuz_Gelmedi]);
    printf("Bekliyor            : %d\n", say[Bekliyor]);
    printf("Devam ediyor        : %d\n", say[Devam_Ediyor]);
    printf("Tamamlandi          : %d\n", say[Tamamlandi]);
    printf("Durum toplami       : %d\n", say[0] + say[1] + say[2] + say[3]);

    if (r.makespan >= 0) printf("Son bitis (makespan): %d\n", r.makespan);
    else                 printf("Son bitis (makespan): henuz tum gorevler tamamlanmadi\n");

    if (r.tamamlanan > 0) {
        printf("Ortalama bekleme    : %.3f\n", r.ortBekleme);
        printf("Ortalama sistemde   : %.3f\n", r.ortSistemde);
    } else {
        printf("Ortalama bekleme    : hesaplanamaz\n");
        printf("Ortalama sistemde   : hesaplanamaz\n");
    }
    if (s->zaman > 0) {
        for (int t = 0; t < TEKNISYEN_SAYISI; t++)
            printf("T%d kullanim orani   : %%%.3f\n", t + 1,
                   100.0 * s->tekn[t].TOPLAM_CALISMA_SURESI / s->zaman);
        printf("Genel kullanim orani: %%%.3f\n", r.genelKullanim);
    } else {
        printf("Kullanim oranlari   : hesaplanamaz\n");
    }
}

/* ------------------------------------------------------------------ */
/*  Ekranlar                                                           */
/* ------------------------------------------------------------------ */
static void gorevSatiriYaz(const Gorevler *g) {
    char tek[16] = "-";
    if (g->GUNCEL_TEKNISYEN >= 0) snprintf(tek, sizeof tek, "T%d", g->GUNCEL_TEKNISYEN + 1);
    printf("%-7d %-7d %-6d %-8d %-14s %-9s %-6d\n",
           g->ID, g->GELIS_ZAMANI, g->SURE, g->ONCELIK,
           gorevDurumAdi(g->DURUM), tek, g->KALAN_SURE);
}

static void listeBasligi(void) {
    printf("%-7s %-7s %-6s %-8s %-14s %-9s %-6s\n",
           "ID", "Gelis", "Sure", "Oncelik", "Durum", "Teknisyen", "Kalan");
}

/* filtre: -1 = hepsi, aksi halde sadece o durumdaki gorevler. ID sirali, sayfali. */
static void gorevleriListele(const Sistem *s, int filtre) {
    int toplam = 0;
    for (int i = 0; i < s->gorevSayisi; i++)
        if (filtre < 0 || (int)s->gorevler[i].DURUM == filtre) toplam++;
    if (toplam == 0) { printf("\nBu durumda bir gorev bulunamadi.\n"); return; }

    printf("\n");
    listeBasligi();
    int sayac = 0;
    for (int i = 0; i < s->gorevSayisi; i++) {
        const Gorevler *g = &s->gorevler[i];
        if (filtre >= 0 && (int)g->DURUM != filtre) continue;
        gorevSatiriYaz(g);
        sayac++;
        if (sayac % SAYFA_BOYUTU == 0 && sayac < toplam) {
            char buf[16];
            if (!satirOku("-- Devam: Enter, cikis: q --> ", buf, sizeof buf)) return;
            if (buf[0] == 'q' || buf[0] == 'Q') return;
            listeBasligi();
        }
    }
    printf("(%d gorev listelendi)\n", toplam);
}

static void durumagoreListele(const Sistem *s) {
    while (true) {
        printf("\n---Durumlar---\n1-Henuz gelmedi\n2-Bekliyor\n3-Devam Ediyor\n4-Tamamlandi\n0-Geri\n");
        long secim;
        if (!tamSayiAl("Gormek istediginiz durumun numarasi--> ", &secim)) return;
        if (secim == 0) return;
        if (secim < 1 || secim > 4) { printf("Gecersiz gorev durumu sectiniz.\n"); continue; }
        gorevleriListele(s, (int)secim - 1);
        return;
    }
}

static void sorgulaID(const Sistem *s) {
    while (true) {
        long id;
        if (!tamSayiAl("\nSorgulamak istediginiz gorev ID (iptal icin 0)--> ", &id)) return;
        if (id == 0) return;
        const Gorevler *g = NULL;
        for (int i = 0; i < s->gorevSayisi; i++)
            if (s->gorevler[i].ID == id) { g = &s->gorevler[i]; break; }
        if (g == NULL) { printf("Bu ID'de gorev bulunamadi.\n"); continue; }

        printf("\nGorev ID          : %d\n", g->ID);
        printf("Gorev turu        : %s\n", g->GOREV_TURU);
        printf("Konum             : %s\n", g->KONUM);
        printf("Gelis zamani      : %d\n", g->GELIS_ZAMANI);
        printf("Toplam sure       : %d\n", g->SURE);
        printf("Kalan sure        : %d\n", g->KALAN_SURE);
        printf("Oncelik           : %d\n", g->ONCELIK);
        printf("Durum             : %s\n", gorevDurumAdi(g->DURUM));
        if (g->GUNCEL_TEKNISYEN >= 0) printf("Guncel teknisyen  : T%d\n", g->GUNCEL_TEKNISYEN + 1);
        else                          printf("Guncel teknisyen  : -\n");
        if (g->ILK_BASLAMA_ZAMANI >= 0) printf("Ilk baslama       : %d\n", g->ILK_BASLAMA_ZAMANI);
        else                            printf("Ilk baslama       : -\n");
        if (g->DURUM == Tamamlandi) {
            printf("Tamamlanma zamani : %d\n", g->BITIS_ZAMANI);
            printf("Son bitiren       : T%d\n", g->SON_TEKNISYEN_ID);
            printf("Toplam bekleme    : %d\n", g->BITIS_ZAMANI - g->GELIS_ZAMANI - g->SURE);
        } else {
            printf("Tamamlanma zamani : -\n");
        }
        return;
    }
}

static void teknisyenleriGoster(const Sistem *s) {
    printf("\n===== TEKNISYENLER (Zaman: %d) =====\n", s->zaman);
    for (int t = 0; t < TEKNISYEN_SAYISI; t++) {
        const Teknisyen *k = &s->tekn[t];
        printf("T%d | Durum: %-8s | ", k->IDT, teknisyenDurumAdi(k->DURUMT));
        if (k->AKTIF_GOREV >= 0) {
            const Gorevler *g = &s->gorevler[k->AKTIF_GOREV];
            printf("Gorev ID: %-5d | Kalan: %-4d | ", g->ID, g->KALAN_SURE);
        } else {
            printf("Gorev ID: %-5s | Kalan: %-4s | ", "-", "-");
        }
        printf("Toplam calisma: %-4d", k->TOPLAM_CALISMA_SURESI);
        if (s->alg == Alg_RoundRobin) {
            if (k->AKTIF_GOREV >= 0) printf(" | Dilimde kalan: %d", k->QUANTUM_KALAN_SURE);
            else                     printf(" | Dilimde kalan: -");
        }
        if (k->DURUMT == Geciste) printf(" | Gecis kalan: %d", k->GECIS_KALAN);
        printf(" | Son konum: %s\n", k->SON_KONUM[0] ? k->SON_KONUM : "-");
    }
}

/* ------------------------------------------------------------------ */
/*  Menu islemleri                                                     */
/* ------------------------------------------------------------------ */
static void algoritmaSec(Sistem *s) {
    while (true) {
        printf("\n-----ALGORITMALAR-----\n");
        printf("1-Shortest Job\n2-Priority\n3-Round Robin\n4-Kendi Algoritmam (Konum Duyarli)\n0-Geri\n");
        long secim;
        if (!tamSayiAl("Algoritma seciminizi giriniz--> ", &secim)) return;
        if (secim == 0) return;
        if (secim < 1 || secim > 4) { printf("Gecersiz algoritma sectiniz.\n"); continue; }
        Alg_Tipleri yeni = (Alg_Tipleri)(secim - 1);
        if (yeni == Alg_RoundRobin) {
            long q;
            while (true) {
                if (!tamSayiAl("Round Robin zaman dilimi (quantum) giriniz--> ", &q)) return;
                if (q >= 1 && q <= 1000000) break;
                printf("Quantum pozitif bir tam sayi olmali.\n");
            }
            s->quantum = (int)q;
        }
        s->alg = yeni;
        s->algSecildi = true;
        sifirla(s);
        printf("\n%s secildi. Simulasyon zaman 0'dan baslatildi, ilk atamalar yapildi.\n",
               algoritmaAdi(s->alg));
        return;
    }
}

static bool algoritmaVarMi(const Sistem *s) {
    if (!s->algSecildi) { printf("\nOnce bir algoritma seciniz (menu 1).\n"); return false; }
    return true;
}

static void nBirimIlerlet(Sistem *s) {
    long n;
    if (!tamSayiAl("Kac birim ilerletilsin (N > 0)--> ", &n)) return;
    if (n <= 0 || n > LIMIT_ZAMAN) { printf("N, 1 ile %ld arasinda olmali.\n", LIMIT_ZAMAN); return; }
    if (s->zaman + n > LIMIT_ZAMAN) { printf("Zaman siniri (%ld) asilamaz.\n", LIMIT_ZAMAN); return; }
    zamanaGit(s, s->zaman + (int)n);
    printf("Guncel zaman: %d\n", s->zaman);
}

static void belirliZamanaGit(Sistem *s) {
    long hedef;
    if (!tamSayiAl("Gidilecek zaman (>= 0)--> ", &hedef)) return;
    if (hedef < 0 || hedef > LIMIT_ZAMAN) { printf("Hedef zaman 0 ile %ld arasinda olmali.\n", LIMIT_ZAMAN); return; }
    if (hedef < s->zaman) {          /* gecmise donus: basindan yeniden hesapla */
        sifirla(s);
    }
    zamanaGit(s, (int)hedef);
    printf("Guncel zaman: %d\n", s->zaman);
}

/* Yardimci: verilen algoritma/quantum ile isler bitene kadar calistirir. */
static void tamamenCalistir(Sistem *s) {
    long sumSure = 0, maxGelis = 0;
    for (int i = 0; i < s->gorevSayisi; i++) {
        sumSure += s->gorevler[i].SURE;
        if (s->gorevler[i].GELIS_ZAMANI > maxGelis) maxGelis = s->gorevler[i].GELIS_ZAMANI;
    }
    long sinir = maxGelis + 2 * sumSure + s->gorevSayisi + 10;
    sifirla(s);
    while (s->tamamlanan < s->gorevSayisi && s->zaman < sinir) birimIlerlet(s);
}

/* Menu 11 (ek): dort algoritmayi ayni dosyada karsilastirir (rapor icin). */
static void algoritmalariKarsilastir(Sistem *s) {
    long q;
    while (true) {
        if (!tamSayiAl("Round Robin icin quantum degeri--> ", &q)) return;
        if (q >= 1 && q <= 1000000) break;
        printf("Quantum pozitif bir tam sayi olmali.\n");
    }
    bool eskiVar = s->algSecildi;
    Alg_Tipleri eskiAlg = s->alg;
    int eskiQ = s->quantum, eskiZaman = s->zaman;

    printf("\n%-34s %-10s %-12s %-12s %-12s\n", "Algoritma", "Makespan", "Ort.Bekleme", "Ort.Sistemde", "Genel Kull.");
    for (int a = 0; a < 4; a++) {
        s->alg = (Alg_Tipleri)a;
        s->quantum = (int)q;
        s->algSecildi = true;
        tamamenCalistir(s);
        Istatistik r = istatistikHesapla(s);
        printf("%-34s %-10d %-12.3f %-12.3f %%%-11.3f\n", algoritmaAdi(s->alg),
               r.makespan, r.ortBekleme, r.ortSistemde, r.genelKullanim);
    }
    /* onceki durumu geri yukle */
    s->quantum = eskiQ;
    s->alg = eskiAlg;
    s->algSecildi = eskiVar;
    if (eskiVar) { sifirla(s); zamanaGit(s, eskiZaman); }
    else         { gorevleriBaslangicaAl(s); }
}

static void anaMenu(Sistem *s) {
    printf("\nTeknisyen Gorevlendirme Sistemine Hosgeldiniz\n");
    while (!girdiBitti) {
        printf("\n-----ANA MENU-----\n");
        printf("Guncel zaman: %d | Algoritma: %s", s->zaman,
               s->algSecildi ? algoritmaAdi(s->alg) : "secilmedi");
        if (s->algSecildi && s->alg == Alg_RoundRobin) printf(" | Quantum: %d", s->quantum);
        printf("\n");
        printf("1-Algoritma sec veya degistir\n");
        printf("2-Tum gorevleri listele\n");
        printf("3-Gorevleri durumuna gore listele\n");
        printf("4-Gorev ID ile sorgula\n");
        printf("5-Teknisyenlerin durumunu goster\n");
        printf("6-Zamani 1 birim ilerlet\n");
        printf("7-Zamani N birim ilerlet\n");
        printf("8-Belirli bir zamana git\n");
        printf("9-Istatistikleri goster\n");
        printf("10-Simulasyonu sifirla\n");
        printf("11-Algoritmalari karsilastir (ek)\n");
        printf("0-Cikis\n");
        long secim;
        if (!tamSayiAl("Seciminiz--> ", &secim)) break;
        switch (secim) {
            case 1:  algoritmaSec(s); break;
            case 2:  gorevleriListele(s, -1); bekle(); break;
            case 3:  durumagoreListele(s); bekle(); break;
            case 4:  sorgulaID(s); bekle(); break;
            case 5:
                if (algoritmaVarMi(s)) teknisyenleriGoster(s);
                bekle(); break;
            case 6:
                if (algoritmaVarMi(s)) { zamanaGit(s, s->zaman + 1); printf("Guncel zaman: %d\n", s->zaman); }
                break;
            case 7:  if (algoritmaVarMi(s)) nBirimIlerlet(s); break;
            case 8:  if (algoritmaVarMi(s)) belirliZamanaGit(s); break;
            case 9:
                if (algoritmaVarMi(s)) istatistikleriGoster(s);
                bekle(); break;
            case 10:
                if (algoritmaVarMi(s)) { sifirla(s); printf("Simulasyon sifirlandi (zaman 0).\n"); }
                break;
            case 11: algoritmalariKarsilastir(s); bekle(); break;
            case 0:  return;
            default: printf("Gecersiz bir secenek sectiniz.\n"); break;
        }
    }
}

int main(void) {
    char yol[512];
    while (true) {
        if (!satirOku("gorevler.txt dosyasinin yolunu giriniz (cikis icin q)--> ", yol, sizeof yol))
            return EXIT_SUCCESS;
        if (strcmp(yol, "q") == 0) return EXIT_SUCCESS;
        int n = DosyaOku(yol, &sistem);
        if (n > 0) break;
        if (n == 0) printf("Dosyada gecerli gorev yok, baska bir dosya deneyin.\n");
    }
    sistem.quantum = 0;
    sistem.alg = Alg_shortesJob;
    sistem.algSecildi = false;
    gorevleriBaslangicaAl(&sistem);
    anaMenu(&sistem);
    return EXIT_SUCCESS;
}
