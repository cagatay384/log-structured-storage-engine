# Log-Structured Storage Engine

Sıfırdan C ile yazılmış, append-only bir dosya formatı kullanan basit bir key-value storage engine. Bitcask, LevelDB, RocksDB gibi production sistemlerin temelindeki fikri (append-only log, in-memory index, tombstone ile silme, compaction) küçük ölçekte elle uygulamak için yazıldı.

Bu proje, ["Log-Structured Storage Engine Nedir? Bir Veritabanının Perde Arkasında Neler Oluyor?"](https://medium.com/huawei-student-developers-turkiye/log-structured-storage-engine-nedir-bir-veritabanının-perde-arkasında-neler-oluyor-85e7878e85a3) başlıklı Medium yazısının pratik karşılığıdır.

## Fikir

- **Append-only log**: Her yazma, güncelleme ve silme işlemi dosyanın sonuna yeni bir kayıt olarak eklenir. Var olan hiçbir kayıt yerinde değiştirilmez.
- **In-memory index**: Her key'in dosyadaki en güncel kaydının byte offset'i bellekte bir tabloda (`index_table`) tutulur. Okuma işlemi dosyayı taramaz, doğrudan ilgili offset'e atlar (ortalama O(1)).
- **Tombstone ile silme**: Bir kaydı fiziksel olarak silmek yerine "bu key artık geçersiz" anlamına gelen özel bir kayıt (tombstone) yazılır.
- **Compaction**: Zamanla biriken eski/geçersiz kayıtları temizlemek için dosya baştan taranır, her key'in sadece en güncel değeri yeni bir dosyaya yazılır ve eski dosyanın atomik olarak yerine geçirilir.

## Build ve çalıştırma

```bash
make        # derler
make run    # derler ve çalıştırır
make clean  # derlenen binary ve veri dosyalarını temizler
```

Ya da doğrudan:

```bash
cc -Wall -Wextra -std=c11 -o database src/database.c
./database
```

## Sınırlamalar

Bu proje kavramları elle dokunarak anlamak için yazıldı, production kullanımı için değil:

- Concurrency yok, tek thread.
- `MAX_KEYS` ile sabit bir üst sınır var; key'ler `int` olarak tutuluyor ve doğrudan `index_table` dizisine indeks olarak kullanılıyor.
- Value boyutu `VALUE_BUFFER_SIZE` ile sınırlı.

## Lisans

MIT
