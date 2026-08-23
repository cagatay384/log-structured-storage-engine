// Log-Structured Key-Value Storage Engine
// Append-only dosya formatı kullanan basit bir veritabanı implementasyonu.
// Her yazma işlemi dosyanın sonuna eklenir, güncelleme ve silme de dahil.

#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

#define LOG_FILE "database.log"
#define MAX_KEYS 100
#define VALUE_BUFFER_SIZE 100

// Silinmiş kaydı temsil eden özel değer.
// length alanına -1 yazılırsa o key tombstone (silinmiş) demektir.
#define TOMBSTONE -1

// Her key'in dosyadaki en güncel kaydının offset'ini tutar.
// -1 ise key ya hiç yazılmamış ya da silinmiş demektir.
long index_table[MAX_KEYS];

static int key_in_range(int key) {
    return key >= 0 && key < MAX_KEYS;
}

// Dosyayı baştan okuyarak index_table'ı yeniden oluşturur.
// Program başladığında ya da garbage_collection sonrasında çağrılır.
// Aynı key için birden fazla kayıt varsa en sondaki (en güncel) kazanır.
void rebuild_index(void) {
    for (int i = 0; i < MAX_KEYS; i++) {
        index_table[i] = -1;
    }

    FILE *file = fopen(LOG_FILE, "rb");
    if (file == NULL) return;

    while (1) {
        // Her kaydın başlangıç konumunu sakla — bu kaydın offset'i olacak
        long offset = ftell(file);
        int key, length;

        if (fread(&key, sizeof(int), 1, file) != 1) break;
        if (fread(&length, sizeof(int), 1, file) != 1) break;

        if (length == TOMBSTONE) {
            // Tombstone kaydı — bu key silinmiş, index'ten kaldır
            if (key_in_range(key)) index_table[key] = -1;
        } else {
            // Value kısmını atla ve index'i güncelle
            fseek(file, length, SEEK_CUR);
            if (key_in_range(key)) {
                index_table[key] = offset;
            }
        }
    }

    fclose(file);
}

// Dosyadaki eski ve geçersiz kayıtları temizler.
// Her key'in sadece en güncel değeri yeni bir dosyaya yazılır,
// ardından eski dosyanın yerini alır — buna "log compaction" denir.
void garbage_collection(void) {
    // Her key'in en güncel değerini heap'te tut
    char *values[MAX_KEYS] = {NULL};

    FILE *file = fopen(LOG_FILE, "rb");
    if (file == NULL) return;

    while (1) {
        int key, length;
        if (fread(&key,    sizeof(int), 1, file) != 1) break;
        if (fread(&length, sizeof(int), 1, file) != 1) break;

        if (!key_in_range(key)) {
            // Bozuk/bilinmeyen key — kaydı atla
            if (length != TOMBSTONE) fseek(file, length, SEEK_CUR);
            continue;
        }

        if (length == TOMBSTONE) {
            // Silinmiş key — eğer daha önce değer tutuluyorsa serbest bırak
            if (values[key] != NULL) {
                free(values[key]);
                values[key] = NULL;
            }
            continue;
        }

        // length derleme zamanında bilinmiyor, bu yüzden heap'ten yer ayırıyoruz.
        // +1 string sonu karakteri '\0' için gerekli.
        char *buf = malloc((size_t)length + 1);
        if (!buf) {
            fseek(file, length, SEEK_CUR);
            continue;
        }

        if (fread(buf, 1, (size_t)length, file) != (size_t)length) {
            free(buf);
            break;
        }
        buf[length] = '\0';

        // Eski değer varsa serbest bırak, yenisiyle değiştir
        if (values[key] != NULL) free(values[key]);
        values[key] = buf;
    }
    fclose(file);

    // Geçici dosyaya sadece güncel değerleri yaz (atomic write pattern)
    // Doğrudan üzerine yazmak yerine geçici dosya kullanıyoruz —
    // yazma sırasında çökme olursa orijinal dosya bozulmaz.
    FILE *tmp = fopen("database.tmp", "wb");
    if (tmp == NULL) {
        for (int i = 0; i < MAX_KEYS; i++) if (values[i]) free(values[i]);
        return;
    }

    for (int i = 0; i < MAX_KEYS; i++) {
        if (values[i] == NULL) continue;
        int length = (int)strlen(values[i]);
        fwrite(&i,        sizeof(int), 1,      tmp);
        fwrite(&length,   sizeof(int), 1,      tmp);
        fwrite(values[i], 1,           length, tmp);
        free(values[i]);
    }
    fclose(tmp);

    // Geçici dosyayı orijinalin yerine geçir
    remove(LOG_FILE);
    rename("database.tmp", LOG_FILE);

    // Offset'ler değiştiği için index'i sıfırdan oluştur
    rebuild_index();
}

// Bir key'i silinmiş olarak işaretler.
// Fiziksel silme yapmaz — dosyaya tombstone kaydı ekler.
// Gerçek temizlik garbage_collection sırasında gerçekleşir.
void delete_value(int key) {
    if (!key_in_range(key)) return;

    FILE *file = fopen(LOG_FILE, "ab");
    if (file == NULL) return;

    int tombstone = TOMBSTONE;
    fwrite(&key,       sizeof(int), 1, file);
    fwrite(&tombstone, sizeof(int), 1, file);

    fclose(file);

    // Index'i hemen güncelle — get_value artık "bulunamadı" dönsün
    index_table[key] = -1;
}

// Bir key-value çiftini dosyaya yazar.
// Aynı key daha önce yazılmışsa üzerine yazmaz, sona ekler.
// index_table güncel offset'i gösterdiği için get_value hep en yeniyi okur.
void put_value(int key, char *value) {
    if (!key_in_range(key)) return;

    FILE *file = fopen(LOG_FILE, "ab");
    if (file == NULL) return;

    int length    = (int)strlen(value);
    long offset   = ftell(file);

    fwrite(&key,    sizeof(int), 1,      file);
    fwrite(&length, sizeof(int), 1,      file);
    fwrite(value,   1,           length, file);

    fclose(file);

    // Bu key'in en güncel konumunu index'e kaydet
    index_table[key] = offset;
}

// Bir key'e ait değeri dosyadan okuyup ekrana yazar.
// index_table sayesinde dosyayı baştan taramak gerekmez,
// doğrudan ilgili offset'e atlanır — O(1) okuma.
void get_value(int key) {
    if (!key_in_range(key) || index_table[key] == -1) {
        printf("key bulunamadı\n");
        return;
    }

    FILE *file = fopen(LOG_FILE, "rb");
    if (file == NULL) return;

    // SEEK_SET: dosyanın başından itibaren verilen offset'e git
    fseek(file, index_table[key], SEEK_SET);

    int stored_key, length;
    if (fread(&stored_key, sizeof(int), 1, file) != 1 ||
        fread(&length,     sizeof(int), 1, file) != 1) {
        fclose(file);
        return;
    }

    // Value_BUFFER_SIZE sınırını aşan kayıtlara karşı korunur —
    // aksi halde stack buffer overflow oluşabilirdi.
    if (length < 0 || length >= VALUE_BUFFER_SIZE) {
        printf("kayıt bozuk ya da beklenenden büyük\n");
        fclose(file);
        return;
    }

    char buffer[VALUE_BUFFER_SIZE];
    if (fread(buffer, 1, (size_t)length, file) != (size_t)length) {
        fclose(file);
        return;
    }
    buffer[length] = '\0';

    printf("Key %d ---> %s\n", stored_key, buffer);

    fclose(file);
}

int main(void) {
    rebuild_index();

    put_value(1, "Ali");
    put_value(2, "Veli");
    put_value(1, "Ali Yılmaz");  // key=1 güncellendi

    garbage_collection();        // "Ali" kaydı temizlendi

    get_value(1);                // Ali Yılmaz
    get_value(2);                // Veli

    delete_value(1);             // key=1 tombstone ile silindi
    get_value(1);                // key bulunamadı

    return 0;
}
