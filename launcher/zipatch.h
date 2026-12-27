#pragma once

namespace zipatch {
// Apply a single verified download to a private staging tree, never the live client.
int run(const wchar_t* stage, const wchar_t* patch);
}
