#pragma once

#include <cstddef>
#include <cstdint>

/**
 * Rögzített hosszúságú decimális CAT-mezőt alakít át számmá, felső határral.
 * @param text A mező első karakterére mutató cím.
 * @param length A mező számjegyeinek száma.
 * @param maximum A megengedett legnagyobb érték.
 * @param value A sikeresen kiolvasott szám célváltozója.
 * @return Igaz, ha a mező nem üres, számjegyekből áll és nem lépi túl a határt.
 */
constexpr bool parse_decimal_field(const char *text, size_t length, uint32_t maximum, uint32_t &value) {
    if (length == 0) {
        return false;
    }
    uint32_t parsed = 0;
    for (size_t i = 0; i < length; ++i) {
        if (text[i] < '0' || text[i] > '9') {
            return false;
        }
        const uint32_t digit = text[i] - '0';
        if (digit > maximum || parsed > (maximum - digit) / 10) {
            return false;
        }
        parsed = parsed * 10 + digit;
    }
    value = parsed;
    return true;
}

/**
 * Rögzített hosszúságú hexadecimális CAT-mezőt ellenőriz és alakít számmá.
 * @param text A mező első karakterére mutató cím.
 * @param length A mező karaktereinek száma; legfeljebb nyolc lehet.
 * @param value A sikeresen kiolvasott szám célváltozója.
 * @return Igaz, ha a mező nem üres és kizárólag hexadecimális számjegyekből áll.
 */
constexpr bool parse_hex_field(const char *text, size_t length, uint32_t &value) {
    constexpr size_t MAX_HEX_DIGITS = sizeof(uint32_t) * 2;
    constexpr unsigned BITS_PER_HEX_DIGIT = 4;
    if (length == 0 || length > MAX_HEX_DIGITS) {
        return false;
    }
    uint32_t parsed = 0;
    for (size_t i = 0; i < length; ++i) {
        const char character = text[i];
        uint32_t digit = 0;
        if (character >= '0' && character <= '9') {
            digit = character - '0';
        } else if (character >= 'a' && character <= 'f') {
            digit = character - 'a' + 10;
        } else if (character >= 'A' && character <= 'F') {
            digit = character - 'A' + 10;
        } else {
            return false;
        }
        parsed = (parsed << BITS_PER_HEX_DIGIT) | digit;
    }
    value = parsed;
    return true;
}
