#pragma once
#include <QString>
#include <optional>

// Shared by the program and its tests. The same program plays two parts: the jukebox and its librarian.
std::optional<int> runHelperRole(int argc, char **argv);
void setIdentity();
QString homeFolder(); // settings, catalogue, covers, log
