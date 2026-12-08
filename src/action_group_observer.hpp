#pragma once
#include "action_group_journal.hpp"
#include <ostream>

namespace standalone::action_group {
using Native = Word (*)(Word,unsigned,Word,Word);
bool Prepare(std::uintptr_t image);
void Status(std::ostream& out);
Word Dispatch(bool enable, Native stock, Word expectedManager, Word manager, unsigned group,
              Word third, Word fourth, Word component);
}
