#pragma once

// Независимый эталон: своя реализация кода Хэмминга (SECDED) и формата архива,
// написанная по тому, что делает код лабы, но другой структурой. Нужна, чтобы
// ловить парный баг в кодере и декодере: проверка «закодировали — раскодировали
// — совпало» такой баг пропускает, а сравнение байтов с эталоном — нет.
//
// Отличия по устройству:
//   * здесь блок живёт как вектор битовых значений, а не как упакованные байты;
//   * синдром считается как XOR индексов единичных позиций, а не отдельным
//     проходом на каждый контрольный бит;
//   * позиции данных перечисляются отбрасыванием степеней двойки по сдвигам.

#include <cstdint>
#include <string>
#include <vector>

namespace ref {

using Bytes = std::vector<unsigned char>;
using Bits = std::vector<unsigned char>;

// Геометрия блока для k информационных битов.
struct Shape {
  uint32_t data_bits = 0;
  uint32_t parity_bits = 0;
  uint32_t code_bits = 0;
  uint32_t code_bytes = 0;
  std::vector<uint32_t> data_positions;
};

Shape ShapeOf(uint32_t data_bits);

// Биты байтов, младший бит байта идёт первым.
Bits BitsOf(const Bytes& bytes);
Bytes BytesOf(const Bits& bits);

// Один блок: k битовых значений -> упакованные байты кодового слова.
Bytes EncodeBlock(const Shape& shape, const Bits& data);

struct Decoded {
  bool corrupted = false;
  bool corrected = false;
  Bits data;
};

Decoded DecodeBlock(const Shape& shape, const Bytes& code);

// Поток: биты полезных данных режутся на блоки по k, хвост дополняется нулями.
Bytes EncodeStream(uint32_t data_bits, const Bytes& payload);

uint64_t BlockCount(uint64_t raw_bytes, uint32_t data_bits);
uint64_t EncodedSize(uint64_t raw_bytes, uint32_t data_bits);

// Формат архива лабы.
inline constexpr uint32_t kMagic = 0x48414631;
inline constexpr uint32_t kHeaderDataBits = 11;
inline constexpr uint32_t kRawHeaderSize = 32;

struct Entry {
  std::string name;
  Bytes content;
  uint32_t data_bits = 11;
};

// 32 сырых байта заголовка записи до кодирования.
Bytes RawHeader(const Entry& entry);

// Заголовок + имя + данные, всё закодированное.
Bytes EncodeEntry(const Entry& entry);
Bytes EncodeArchive(const std::vector<Entry>& entries);

}  // namespace ref
