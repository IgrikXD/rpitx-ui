/**
 * @file ft8_message.cpp
 * @brief FT8 message packing implementation.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 04.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include "ft8_message.h"

#include <algorithm>
#include <charconv>
#include <optional>
#include <system_error>
#include <vector>

namespace pift8 {
    namespace {
        /**
         * @brief Values of a 28-bit callsign field below the hash codes: DE, QRZ, CQ and CQ with a modifier.
         */
        constexpr uint32_t TOKEN_COUNT{2'063'592};

        /**
         * @brief Number of 22-bit hash codes, the values of a 28-bit callsign field behind the tokens.
         */
        constexpr uint32_t HASH22_COUNT{4'194'304};

        /**
         * @brief Values of a 28-bit callsign field for DE, QRZ and CQ.
         */
        constexpr uint32_t DE_TOKEN{0};
        constexpr uint32_t QRZ_TOKEN{1};
        constexpr uint32_t CQ_TOKEN{2};

        /**
         * @brief Value of a 28-bit callsign field for CQ 000, the first of CQ 000 - CQ 999.
         */
        constexpr uint32_t CQ_NUMBER_TOKEN{3};

        /**
         * @brief Value of a 28-bit callsign field for CQ with a modifier of four blanks, the start of the
         *        modifiers of one to four letters.
         */
        constexpr uint32_t CQ_LETTERS_TOKEN{1'003};

        /**
         * @brief Number of 4-character grids, the values of the 15-bit grid field below its other entries.
         */
        constexpr uint32_t GRID_COUNT{18 * 18 * 10 * 10};

        /**
         * @brief Values of the 15-bit grid field behind the grids for no entry, RRR, RR73 and 73.
         */
        constexpr uint32_t NO_ENTRY{GRID_COUNT + 1};
        constexpr uint32_t RRR_ENTRY{GRID_COUNT + 2};
        constexpr uint32_t RR73_ENTRY{GRID_COUNT + 3};
        constexpr uint32_t SEVENTY_THREE_ENTRY{GRID_COUNT + 4};

        /**
         * @brief Value of the 15-bit grid field for a report of 0 dB.
         */
        constexpr int ZERO_REPORT_ENTRY{static_cast<int>(GRID_COUNT) + 35};

        /**
         * @brief Lowest and highest report in dB that receivers print back as it was sent.
         */
        constexpr int MIN_REPORT{-50};
        constexpr int MAX_REPORT{50};

        /**
         * @brief Reports below this one in dB are moved above +50 dB by REPORT_WRAP.
         */
        constexpr int MIN_DIRECT_REPORT{-30};
        constexpr int REPORT_WRAP{101};

        /**
         * @brief Characters of the first position of a standard callsign: blank, digits and letters.
         */
        constexpr std::string_view FIRST_POSITION_CHARACTERS{" 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"};

        /**
         * @brief Characters of the second position of a standard callsign: digits and letters.
         */
        constexpr std::string_view SECOND_POSITION_CHARACTERS{"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"};

        /**
         * @brief Characters of the last three positions of a standard callsign: blank and letters.
         */
        constexpr std::string_view SUFFIX_CHARACTERS{" ABCDEFGHIJKLMNOPQRSTUVWXYZ"};

        /**
         * @brief Characters of a callsign sent in full or as a hash code.
         */
        constexpr std::string_view FULL_CALLSIGN_CHARACTERS{" 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ/"};

        /**
         * @brief Characters of a callsign typed in a message: those of FULL_CALLSIGN_CHARACTERS without the blank.
         */
        constexpr std::string_view CALLSIGN_CHARACTERS{FULL_CALLSIGN_CHARACTERS.substr(1)};

        /**
         * @brief Characters of a free text message.
         */
        constexpr std::string_view FREE_TEXT_CHARACTERS{" 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ+-./?"};

        /**
         * @brief Longest callsign sent in full or as a hash code, and the shortest one sent as a hash code.
         */
        constexpr std::size_t MAX_FULL_CALLSIGN_LENGTH{11};
        constexpr std::size_t MIN_HASHED_CALLSIGN_LENGTH{3};

        /**
         * @brief Longest standard callsign.
         */
        constexpr std::size_t MAX_STANDARD_CALLSIGN_LENGTH{6};

        /**
         * @brief Multiplier of the hash codes of callsigns.
         */
        constexpr uint64_t HASH_MULTIPLIER{47'055'833'459};

        /**
         * @brief Hexadecimal digits of telemetry and the highest number of them.
         */
        constexpr std::string_view HEXADECIMAL_DIGITS{"0123456789ABCDEF"};
        constexpr std::size_t MAX_TELEMETRY_DIGITS{18};

        /**
         * @brief Message types as the n3 and i3 fields of the payload give them.
         */
        constexpr uint32_t FREE_TEXT_N3{0};
        constexpr uint32_t TELEMETRY_N3{5};
        constexpr uint32_t TYPE_0_I3{0};
        constexpr uint32_t STANDARD_I3{1};
        constexpr uint32_t PORTABLE_I3{2};
        constexpr uint32_t NONSTANDARD_I3{4};

        [[nodiscard]] constexpr bool isDigit(char ch) noexcept {
            return ch >= '0' && ch <= '9';
        }

        [[nodiscard]] constexpr bool isLetter(char ch) noexcept {
            return ch >= 'A' && ch <= 'Z';
        }

        /**
         * @brief Appends fields to a payload, the highest bit of every field first.
         */
        class PayloadWriter {
        public:
            constexpr void put(uint64_t value, std::size_t bits) noexcept {
                for (std::size_t bit{bits}; bit-- > 0;) {
                    payload_[position_++] = ((value >> bit) & 1U) != 0;
                }
            }

            [[nodiscard]] constexpr const Payload& payload() const noexcept {
                return payload_;
            }

        private:
            Payload payload_{};
            std::size_t position_{0};
        };

        /**
         * @brief Number of 72 bits, the highest byte first: the free text and telemetry fields are its lowest 71.
         */
        using Number72 = std::array<uint8_t, 9>;

        /**
         * @brief Multiply number by base and add digit.
         */
        constexpr void multiplyAdd(Number72& number, uint32_t base, uint32_t digit) noexcept {
            uint32_t carry{digit};
            for (std::size_t i{number.size()}; i-- > 0;) {
                const uint32_t value{(number[i] * base) + carry};
                number[i] = static_cast<uint8_t>(value & 0xFF);
                carry     = value >> 8;
            }
        }

        /**
         * @brief Write the lowest 71 bits of number, then the n3 and i3 fields of a type 0 message.
         */
        constexpr Payload type0Payload(const Number72& number, uint32_t n3) noexcept {
            PayloadWriter writer;
            writer.put(number[0], 7);
            for (std::size_t i{1}; i < number.size(); ++i) {
                writer.put(number[i], 8);
            }
            writer.put(n3, 3);
            writer.put(TYPE_0_I3, 3);
            return writer.payload();
        }

        /**
         * @brief Payload of a free text message: the first 13 characters of text, right-aligned, as a number
         *        of base 42; a character the alphabet does not have counts as a blank.
         */
        constexpr Payload freeTextPayload(std::string_view text) noexcept {
            std::string_view field{text.substr(0, MAX_FREE_TEXT_LENGTH)};
            while (field.ends_with(' ')) {
                field.remove_suffix(1);
            }
            const std::size_t blanks{MAX_FREE_TEXT_LENGTH - field.size()};
            Number72 number{};
            for (std::size_t i{0}; i < MAX_FREE_TEXT_LENGTH; ++i) {
                const std::size_t index{i < blanks ? 0 : FREE_TEXT_CHARACTERS.find(field[i - blanks])};
                multiplyAdd(number,
                            static_cast<uint32_t>(FREE_TEXT_CHARACTERS.size()),
                            index == std::string_view::npos ? 0 : static_cast<uint32_t>(index));
            }
            return type0Payload(number, FREE_TEXT_N3);
        }

        static_assert(freeTextPayload("TNX BOB 73 GL") ==
                          payloadOf("01100011111011011100111011100010101001001010111000000111111101010000000000000"),
                      "free text must be packed as WSJT-X 2.6.1 (ft8code) packs it");

        /**
         * @brief Position of the call area digit of a callsign of at least three characters: the third character,
         *        else the second one, 0 for none.
         */
        [[nodiscard]] std::size_t callAreaPosition(std::string_view base) noexcept {
            if (isDigit(base[2])) {
                return 2U;
            }
            return isDigit(base[1]) ? 1U : 0U;
        }

        /**
         * @brief Base callsign of word: word itself when it is a standard callsign, the longer part beside its
         *        slash when it is a compound callsign of up to 11 characters.
         *
         * A standard callsign is a prefix of one or two letters or digits, at least one of them a
         * letter, a digit and one to three letters.
         */
        [[nodiscard]] std::optional<std::string_view> baseCallsign(std::string_view word) {
            if (word.size() > MAX_FULL_CALLSIGN_LENGTH ||
                word.find_first_not_of(CALLSIGN_CHARACTERS) != std::string_view::npos) {
                return std::nullopt;
            }
            std::string_view base{word};
            if (const std::size_t slash{word.find('/')};
                slash != std::string_view::npos && slash > 0 && slash + 1 < word.size()) {
                const std::size_t after{word.size() - slash - 1};
                base = slash <= after ? word.substr(slash + 1) : word.substr(0, slash);
            }
            if (base.size() < 3 || base.size() > MAX_STANDARD_CALLSIGN_LENGTH ||
                base.find('/') != std::string_view::npos || (isLetter(base[0]) || isLetter(base[1])) == false) {
                return std::nullopt;
            }
            // One to three letters follow the call area digit.
            const std::size_t area{callAreaPosition(base)};
            const std::string_view suffix{base.substr(area + 1)};
            if (area == 0 || suffix.empty() || suffix.size() > 3 || std::ranges::all_of(suffix, isLetter) == false) {
                return std::nullopt;
            }
            return base;
        }

        /**
         * @brief Callsign of a word in angle brackets, to be sent as its hash code: 3 - 11 characters.
         */
        [[nodiscard]] std::optional<std::string_view> hashedCallsign(std::string_view word) {
            if (word.size() < MIN_HASHED_CALLSIGN_LENGTH + 2 || word.front() != '<' || word.back() != '>') {
                return std::nullopt;
            }
            const std::string_view callsign{word.substr(1, word.size() - 2)};
            if (callsign.size() > MAX_FULL_CALLSIGN_LENGTH ||
                callsign.find_first_not_of(CALLSIGN_CHARACTERS) != std::string_view::npos) {
                return std::nullopt;
            }
            return callsign;
        }

        /**
         * @brief Hash code of a callsign of up to 11 characters, bits wide.
         */
        [[nodiscard]] uint32_t hashCode(std::string_view callsign, int bits) noexcept {
            uint64_t number{0};
            for (std::size_t i{0}; i < MAX_FULL_CALLSIGN_LENGTH; ++i) {
                const char ch{i < callsign.size() ? callsign[i] : ' '};
                number = (number * FULL_CALLSIGN_CHARACTERS.size()) + FULL_CALLSIGN_CHARACTERS.find(ch);
            }
            return static_cast<uint32_t>((HASH_MULTIPLIER * number) >> (64 - bits));
        }

        /**
         * @brief Value of a 28-bit callsign field and the text receivers print for it, empty if they print none.
         */
        struct CallsignField {
            uint32_t value{};
            std::string printed;
        };

        /**
         * @brief Pack DE, QRZ, CQ, CQ_ with its modifier, a callsign in angle brackets or a standard callsign.
         *
         * A modifier of CQ that is neither 3 digits nor 1 - 4 letters is sent as a hash code
         * by WSJT-X, which receivers cannot print.
         */
        [[nodiscard]] CallsignField packCallsign(std::string_view word) {
            if (word == "DE") {
                return {.value = DE_TOKEN, .printed = "DE"};
            }
            if (word == "QRZ") {
                return {.value = QRZ_TOKEN, .printed = "QRZ"};
            }
            if (word == "CQ") {
                return {.value = CQ_TOKEN, .printed = "CQ"};
            }
            if (word.starts_with("CQ_")) {
                const std::string_view modifier{word.substr(3)};
                const std::string printed{"CQ " + std::string{modifier}};
                if (modifier.size() == 3 && std::ranges::all_of(modifier, isDigit)) {
                    uint32_t number{0};
                    std::from_chars(modifier.data(), modifier.data() + modifier.size(), number);
                    return {.value = CQ_NUMBER_TOKEN + number, .printed = printed};
                }
                if (modifier.empty() == false && modifier.size() <= 4 && std::ranges::all_of(modifier, isLetter)) {
                    // The modifier is right-aligned in four characters.
                    uint32_t letters{0};
                    for (std::size_t i{0}; i < 4; ++i) {
                        const std::size_t blanks{4 - modifier.size()};
                        const char ch{i < blanks ? ' ' : modifier[i - blanks]};
                        letters = (letters * static_cast<uint32_t>(SUFFIX_CHARACTERS.size())) +
                                  static_cast<uint32_t>(SUFFIX_CHARACTERS.find(ch));
                    }
                    return {.value = CQ_LETTERS_TOKEN + letters, .printed = printed};
                }
                return {.value = TOKEN_COUNT, .printed = ""};
            }
            if (const auto callsign{hashedCallsign(word)}) {
                return {.value = TOKEN_COUNT + hashCode(*callsign, 22), .printed = std::string{word}};
            }
            // Six positions with the call area digit in the third one: a single-character prefix moves right.
            const std::string field{std::string{isDigit(word[2]) ? "" : " "} + std::string{word} + "      "};
            uint32_t value{static_cast<uint32_t>(FIRST_POSITION_CHARACTERS.find(field[0]))};
            value = (value * static_cast<uint32_t>(SECOND_POSITION_CHARACTERS.size())) +
                    static_cast<uint32_t>(SECOND_POSITION_CHARACTERS.find(field[1]));
            value = (value * 10) + static_cast<uint32_t>(field[2] - '0');
            for (std::size_t i{3}; i < MAX_STANDARD_CALLSIGN_LENGTH; ++i) {
                value = (value * static_cast<uint32_t>(SUFFIX_CHARACTERS.size())) +
                        static_cast<uint32_t>(SUFFIX_CHARACTERS.find(field[i]));
            }
            return {.value = TOKEN_COUNT + HASH22_COUNT + value, .printed = std::string{word}};
        }

        /**
         * @brief Whether the first four characters of word are a 4-character Maidenhead grid.
         */
        [[nodiscard]] bool startsWithGrid(std::string_view word) noexcept {
            return word.size() >= 4 && word[0] >= 'A' && word[0] <= 'R' && word[1] >= 'A' && word[1] <= 'R' &&
                   isDigit(word[2]) && isDigit(word[3]);
        }

        /**
         * @brief Report in dB of a word made of a sign and digits.
         */
        [[nodiscard]] std::optional<int> parseReport(std::string_view word) noexcept {
            if (word.size() < 2 || (word[0] != '+' && word[0] != '-') ||
                std::ranges::all_of(word.substr(1), isDigit) == false) {
                return std::nullopt;
            }
            int magnitude{0};
            if (std::from_chars(word.data() + 1, word.data() + word.size(), magnitude).ec != std::errc{}) {
                return std::nullopt;
            }
            return word[0] == '-' ? -magnitude : magnitude;
        }

        /**
         * @brief Report as receivers print it: a sign and two digits.
         */
        [[nodiscard]] std::string printReport(int report) {
            const int magnitude{report < 0 ? -report : report};
            return std::string{report < 0 ? '-' : '+',
                               static_cast<char>('0' + (magnitude / 10)),
                               static_cast<char>('0' + (magnitude % 10))};
        }

        /**
         * @brief Whether word ends in a suffix (/P or /R) that follows at least three other characters.
         */
        [[nodiscard]] bool hasSuffix(std::string_view word, std::string_view suffix) noexcept {
            return word.size() >= suffix.size() + 3 && word.ends_with(suffix);
        }

        /**
         * @brief Whether a callsign of a standard message is flagged: it ends in /P or /R.
         */
        [[nodiscard]] bool isFlagged(std::string_view word) noexcept {
            return hasSuffix(word, "/P") || hasSuffix(word, "/R");
        }

        /**
         * @brief Callsign field as receivers print it: with suffix behind a flagged callsign of three or more
         *        characters, not behind a hash code or a CQ modifier.
         */
        [[nodiscard]] std::string printedCallsign(std::string_view word, const CallsignField& field,
                                                  std::string_view suffix) {
            const bool callsign{field.printed.size() >= 3 && field.printed.starts_with('<') == false &&
                                field.printed.starts_with("CQ ") == false};
            if (isFlagged(word) && callsign) {
                return field.printed + std::string{suffix};
            }
            return field.printed;
        }

        /**
         * @brief Last part of a standard message: the 15-bit entry of a grid, a report, RRR, RR73, 73 or none,
         *        whether R comes with it, and the text receivers print for it.
         */
        struct StandardEnding {
            uint32_t entry{NO_ENTRY};
            bool roger{};
            std::string printed;
        };

        /**
         * @brief Ending of a standard message: nothing behind two words, a grid with or without R, a report with
         *        or without R, RRR, RR73 or 73 as the last of three or four words.
         * @return The ending, std::nullopt if the words behind the callsigns are none of these.
         */
        [[nodiscard]] std::optional<StandardEnding> parseEnding(const std::vector<std::string>& words) {
            if (words.size() == 2) {
                return StandardEnding{};
            }
            if (words.size() == 4 && words[2] != "R") {
                return std::nullopt;
            }
            const std::string_view last{words.back()};
            if (startsWithGrid(last)) {
                const bool roger{words.size() == 4};
                return StandardEnding{
                    .entry   = static_cast<uint32_t>(((last[0] - 'A') * 18 * 10 * 10) + ((last[1] - 'A') * 10 * 10) +
                                                   ((last[2] - '0') * 10) + (last[3] - '0')),
                    .roger   = roger,
                    .printed = (roger ? "R " : "") + std::string{last.substr(0, 4)},
                };
            }
            const bool rogerReport{last.starts_with("R+") || last.starts_with("R-")};
            if (last.starts_with('+') || last.starts_with('-') || rogerReport) {
                const auto report{parseReport(rogerReport ? last.substr(1) : last)};
                if (report.has_value() == false || *report < MIN_REPORT || *report > MAX_REPORT) {
                    return std::nullopt;
                }
                return StandardEnding{
                    .entry   = static_cast<uint32_t>(ZERO_REPORT_ENTRY + *report +
                                                   (*report < MIN_DIRECT_REPORT ? REPORT_WRAP : 0)),
                    .roger   = rogerReport,
                    .printed = (rogerReport ? "R" : "") + printReport(*report),
                };
            }
            if (last == "RRR") {
                return StandardEnding{.entry = RRR_ENTRY, .roger = false, .printed = "RRR"};
            }
            if (last == "RR73") {
                return StandardEnding{.entry = RR73_ENTRY, .roger = false, .printed = "RR73"};
            }
            if (last == "73") {
                return StandardEnding{.entry = SEVENTY_THREE_ENTRY, .roger = false, .printed = "73"};
            }
            return std::nullopt;
        }

        /**
         * @brief Code of the last word of a nonstandard message: 1 for RRR, 2 for RR73, 3 for 73.
         */
        [[nodiscard]] std::optional<uint32_t> nonstandardEnding(std::string_view word) noexcept {
            if (word == "RRR") {
                return 1U;
            }
            if (word == "RR73") {
                return 2U;
            }
            if (word == "73") {
                return 3U;
            }
            return std::nullopt;
        }

        /**
         * @brief Pack a standard message (types 1 and 2) as WSJT-X does: two callsigns, or DE, QRZ or CQ and a
         *        callsign, then a grid with or without R, a report with or without R, RRR, RR73, 73 or nothing.
         * @return Packed message, std::nullopt if the words do not have the form of one.
         */
        [[nodiscard]] std::optional<PackedMessage> packStandard(const std::vector<std::string>& words) {
            if (words.size() < 2 || words.size() > 4) {
                return std::nullopt;
            }
            const std::string_view first{words[0]};
            const std::string_view second{words[1]};
            const auto firstBase{baseCallsign(first)};
            const auto secondBase{baseCallsign(second)};
            const bool firstHashed{hashedCallsign(first).has_value()};
            const bool secondHashed{hashedCallsign(second).has_value()};
            const bool firstToken{first == "DE" || first == "QRZ" || first == "CQ" || first.starts_with("CQ_")};
            const bool firstSlash{first.find('/') != std::string_view::npos};
            const bool secondSlash{second.find('/') != std::string_view::npos};
            if ((firstBase.has_value() || firstToken || firstHashed) == false ||
                (secondBase.has_value() || secondHashed) == false || (firstHashed && secondSlash) ||
                (secondHashed && firstSlash) || (words.size() == 2 && secondSlash)) {
                return std::nullopt;
            }

            const auto parsedEnding{parseEnding(words)};
            if (parsedEnding == std::nullopt) {
                return std::nullopt;
            }
            const StandardEnding& ending{*parsedEnding};

            // A /P suffix makes the message type 2, where every flagged callsign carries /P instead of /R.
            const bool portable{hasSuffix(first, "/P") || hasSuffix(second, "/P")};
            const CallsignField firstField{packCallsign(firstBase.value_or(first))};
            const CallsignField secondField{packCallsign(secondBase.value_or(second))};

            PayloadWriter writer;
            writer.put(firstField.value, 28);
            writer.put(isFlagged(first) ? 1 : 0, 1);
            writer.put(secondField.value, 28);
            writer.put(isFlagged(second) ? 1 : 0, 1);
            writer.put(ending.roger ? 1 : 0, 1);
            writer.put(ending.entry, 15);
            writer.put(portable ? PORTABLE_I3 : STANDARD_I3, 3);

            const std::string_view suffix{portable ? "/P" : "/R"};
            std::string received{printedCallsign(first, firstField, suffix) + " " +
                                 printedCallsign(second, secondField, suffix)};
            if (ending.printed.empty() == false) {
                received += " " + ending.printed;
            }
            // Receivers print nothing for an unknown token, CQ with R or anything but a grid, or CQ to a hash code.
            const bool cq{received.starts_with("CQ ")};
            if (firstField.printed.empty() || (cq && (ending.roger || ending.entry >= RRR_ENTRY)) ||
                received.starts_with("CQ <")) {
                received.clear();
            }
            return PackedMessage{.payload = writer.payload(), .type = MessageType::Standard, .received = received};
        }

        /**
         * @brief Pack a message with a nonstandard callsign (type 4) as WSJT-X does: CQ and a callsign, or a
         *        callsign in angle brackets and one in full, then RRR, RR73, 73 or nothing.
         * @return Packed message, std::nullopt if the words do not have the form of one.
         */
        [[nodiscard]] std::optional<PackedMessage> packNonstandard(const std::vector<std::string>& words) {
            if (words.size() < 2 || words.size() > 3) {
                return std::nullopt;
            }
            const bool cq{words[0] == "CQ"};
            const auto firstHashed{hashedCallsign(words[0])};
            const auto secondHashed{hashedCallsign(words[1])};
            // The callsign sent in full and the one sent as a hash code, and whether the full one comes first.
            std::string_view full;
            std::string_view hashed;
            bool fullFirst{false};
            if (cq) {
                if (words[1].size() <= 4) {
                    return std::nullopt;
                }
                full   = secondHashed.value_or(words[1]);
                hashed = full;
            } else if (firstHashed.has_value()) {
                full   = secondHashed.value_or(words[1]);
                hashed = *firstHashed;
            } else if (secondHashed.has_value()) {
                full      = words[0];
                hashed    = *secondHashed;
                fullFirst = true;
            } else {
                return std::nullopt;
            }
            if (full.size() > MAX_FULL_CALLSIGN_LENGTH ||
                full.find_first_not_of(CALLSIGN_CHARACTERS) != std::string_view::npos) {
                return std::nullopt;
            }
            // CQ has no third word.
            uint32_t ending{0};
            if (words.size() == 3 && cq == false) {
                const auto code{nonstandardEnding(words[2])};
                if (code == std::nullopt) {
                    return std::nullopt;
                }
                ending = *code;
            }

            // The full callsign is right-aligned in 11 characters.
            uint64_t fullNumber{0};
            const std::size_t blanks{MAX_FULL_CALLSIGN_LENGTH - full.size()};
            for (std::size_t i{0}; i < MAX_FULL_CALLSIGN_LENGTH; ++i) {
                const char ch{i < blanks ? ' ' : full[i - blanks]};
                fullNumber = (fullNumber * FULL_CALLSIGN_CHARACTERS.size()) + FULL_CALLSIGN_CHARACTERS.find(ch);
            }

            PayloadWriter writer;
            writer.put(hashCode(hashed, 12), 12);
            writer.put(fullNumber, 58);
            writer.put(fullFirst ? 1 : 0, 1);
            writer.put(ending, 2);
            writer.put(cq ? 1 : 0, 1);
            writer.put(NONSTANDARD_I3, 3);

            const std::string hashedText{"<" + std::string{hashed} + ">"};
            std::string received;
            if (cq) {
                received = "CQ " + std::string{full};
            } else if (fullFirst) {
                received = std::string{full} + " " + hashedText;
            } else {
                received = hashedText + " " + std::string{full};
            }
            if (ending != 0) {
                received += " " + words[2];
            }
            return PackedMessage{.payload = writer.payload(), .type = MessageType::Nonstandard, .received = received};
        }

        /**
         * @brief Pack a word of up to 18 hexadecimal digits as telemetry (type 0.5), as WSJT-X does.
         * @return Packed message, std::nullopt if the word is no telemetry: its value must fit into 71 bits.
         */
        [[nodiscard]] std::optional<PackedMessage> packTelemetry(std::string_view word) {
            if (word.empty() || word.size() > MAX_TELEMETRY_DIGITS ||
                word.find_first_not_of(HEXADECIMAL_DIGITS) != std::string_view::npos) {
                return std::nullopt;
            }
            Number72 number{};
            for (const char ch: word) {
                multiplyAdd(number, 16, static_cast<uint32_t>(HEXADECIMAL_DIGITS.find(ch)));
            }
            if ((number[0] & 0x80U) != 0) {
                return std::nullopt;
            }
            // Receivers print the digits without leading zeros.
            const std::size_t firstDigit{word.find_first_not_of('0')};
            const std::string received{firstDigit == std::string_view::npos ? "" : word.substr(firstDigit)};
            return PackedMessage{
                .payload = type0Payload(number, TELEMETRY_N3), .type = MessageType::Telemetry, .received = received};
        }

        /**
         * @brief Pack a message as free text (type 0.0), as WSJT-X does: its first 13 characters, a character
         *        the alphabet does not have sent as a blank.
         */
        [[nodiscard]] PackedMessage packFreeText(std::string_view message) {
            std::string received{message.substr(0, MAX_FREE_TEXT_LENGTH)};
            std::ranges::replace_if(
                received, [](char ch) { return FREE_TEXT_CHARACTERS.find(ch) == std::string_view::npos; }, ' ');
            const std::size_t first{received.find_first_not_of(' ')};
            received =
                first == std::string::npos ? "" : received.substr(first, received.find_last_not_of(' ') - first + 1);
            return PackedMessage{
                .payload = freeTextPayload(message), .type = MessageType::FreeText, .received = received};
        }

        /**
         * @brief Whether a free text message carries message as it is written.
         */
        [[nodiscard]] bool isFreeText(std::string_view message) noexcept {
            return message.empty() == false && message.size() <= MAX_FREE_TEXT_LENGTH &&
                   message.find_first_not_of(FREE_TEXT_CHARACTERS) == std::string_view::npos;
        }
    }  // namespace

    std::string normalizeMessage(std::string_view message) {
        std::string normalized;
        for (const char ch: message) {
            if (ch == ' ' && (normalized.empty() || normalized.back() == ' ')) {
                continue;
            }
            normalized += ch >= 'a' && ch <= 'z' ? static_cast<char>(ch - 'a' + 'A') : ch;
        }
        if (normalized.ends_with(' ')) {
            normalized.pop_back();
        }
        return normalized;
    }

    PackedMessage packMessage(std::string_view message) {
        std::vector<std::string> words;
        for (std::size_t start{0}; start < message.size();) {
            const std::size_t end{std::min(message.find(' ', start), message.size())};
            words.emplace_back(message.substr(start, end - start));
            start = end + 1;
        }
        // CQ with a modifier: three digits or up to four letters between CQ and a callsign.
        if (words.size() >= 3 && words[0] == "CQ" && baseCallsign(words[2]).has_value()) {
            words[0] = "CQ_" + words[1].substr(0, 10);
            words.erase(words.begin() + 1);
        }
        // A single word that is no CQ, DE or QRZ is telemetry when it is hexadecimal.
        std::optional<PackedMessage> packed;
        if (words.size() == 1 && words[0] != "CQ" && words[0] != "DE" && words[0] != "QRZ") {
            packed = packTelemetry(words[0]);
        }
        if (packed.has_value() == false) {
            packed = packStandard(words);
        }
        if (packed.has_value() == false) {
            packed = packNonstandard(words);
        }
        if (packed.has_value() == false || (packed->received != message && isFreeText(message))) {
            packed = packFreeText(message);
        }
        return *packed;
    }
}  // namespace pift8
