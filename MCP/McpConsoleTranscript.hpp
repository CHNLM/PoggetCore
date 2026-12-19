#pragma once
#include <algorithm>
#include <string>

namespace PoggetCore::MCP {

// Convert a console display stream into readable scrollback. Cursor movements
// become line boundaries; OSC/title and other display controls are discarded.
// This intentionally represents a command transcript rather than a screen grid.
class TranscriptFilter {
public:
    std::wstring Filter(const std::wstring& input) {
        std::wstring result;
        for (wchar_t character : input) {
            if (state_ != State::text) {
                if (++escapeLength_ > 256) { state_ = State::text; sequence_.clear(); }
                else if (state_ == State::escape) {
                    state_ = character == L'[' ? State::csi : character == L']' ? State::osc : State::text;
                    sequence_.clear();
                    continue;
                } else if (state_ == State::csi) {
                    if (character >= 0x40 && character <= 0x7e) {
                        MoveCursor(character, result);
                        state_ = State::text;
                    } else sequence_ += character;
                    continue;
                } else if (state_ == State::osc) {
                    if (character == L'\a') state_ = State::text;
                    else if (character == 27) state_ = State::oscEscape;
                    continue;
                } else {
                    state_ = character == L'\\' ? State::text : State::osc;
                    continue;
                }
            }
            if (character == 27) { state_ = State::escape; escapeLength_ = 0; }
            else if (character == L'\r') pendingReturn_ = true;
            else if (character == L'\n') NewLine(result);
            else if (character == L'\t' || (character >= 32 && character != 127)) {
                if (pendingReturn_ && lineHasText_) NewLine(result);
                pendingReturn_ = false;
                result += character;
                lineHasText_ = true;
                blankLines_ = 0;
                column_ += character == L'\t' ? 4 : 1;
            }
        }
        return result;
    }

private:
    enum class State { text, escape, csi, osc, oscEscape };
    void NewLine(std::wstring& result) {
        if (++blankLines_ <= 2) result += L'\n';
        lineHasText_ = pendingReturn_ = false;
        column_ = 1;
        ++row_;
    }
    unsigned Parameter(size_t index, unsigned fallback = 1) const {
        unsigned value = 0;
        size_t field = 0;
        for (wchar_t c : sequence_) {
            if (c == L';') {
                if (field++ == index) return value ? value : fallback;
                value = 0;
            } else if (c >= L'0' && c <= L'9') value = (std::min)(32768U, value * 10 + static_cast<unsigned>(c - L'0'));
            else return fallback;
        }
        return field == index && value ? value : fallback;
    }
    void SetPosition(unsigned row, unsigned column, std::wstring& result) {
        if (lineHasText_ && (row != row_ || (pendingReturn_ && column <= column_))) NewLine(result);
        row_ = row;
        column_ = column;
        pendingReturn_ = false;
    }
    void MoveCursor(wchar_t command, std::wstring& result) {
        if (!sequence_.empty() && (sequence_[0] == L'?' || sequence_[0] == L'>')) return;
        switch (command) {
        case L'H': case L'f': SetPosition(Parameter(0), Parameter(1), result); break;
        case L'd': SetPosition(Parameter(0), column_, result); break;
        case L'B': case L'e': SetPosition(row_ + Parameter(0), command == L'e' ? 1 : column_, result); break;
        case L'A': case L'F': SetPosition(row_ > Parameter(0) ? row_ - Parameter(0) : 1,
            command == L'F' ? 1 : column_, result); break;
        case L'G': SetPosition(row_, Parameter(0), result); break;
        case L'C': column_ += Parameter(0); break;
        case L'D': column_ = column_ > Parameter(0) ? column_ - Parameter(0) : 1; break;
        case L'J': if (Parameter(0, 0) == 2) SetPosition(1, 1, result); break;
        default: break;
        }
    }
    State state_ = State::text;
    std::wstring sequence_;
    unsigned escapeLength_ = 0, row_ = 1, column_ = 1, blankLines_ = 0;
    bool pendingReturn_ = false, lineHasText_ = false;
};
} // namespace PoggetCore::MCP
