#include "manager.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
using namespace manager;
namespace fs = std::filesystem;
static void write(const char *file, const char *content) {
  std::ofstream(NOTE4_DATA_DIR "/" + std::string(file)) << content;
}
int main() {
  fs::remove_all(NOTE4_DATA_DIR);
  fs::create_directories(NOTE4_DATA_DIR);
  Store store;
  assert(store.init());
  assert(number(store.state(), "revision") == 0);
  std::string error;
  Json candidate(cJSON_Duplicate(store.state(), true));
  assert(store.commit(candidate.get(), 0, error));
  assert(number(store.state(), "revision") == 1);
  assert(!store.commit(candidate.get(), 0, error));
  assert(error == "revision_conflict");
  assert(store.commit(candidate.get(), 1, error));
  write("staged", "interrupted upload");
  Store partial;
  assert(partial.init());
  assert(number(partial.state(), "revision") == 2);
  // Crash after current -> previous, before staged -> current.
  fs::rename(NOTE4_DATA_DIR "/state", NOTE4_DATA_DIR "/previous");
  Store rotated;
  assert(rotated.init());
  assert(number(rotated.state(), "revision") == 2);
  // A corrupt current file must never replace the known-good previous
  // generation.
  write("state", "bad checksum");
  Store recovered;
  assert(recovered.init());
  assert(number(recovered.state(), "revision") == 2);
  assert(recovered.commit(candidate.get(), 2, error));
  write("state", "torn current");
  Store verifyPrevious;
  assert(verifyPrevious.init());
  assert(number(verifyPrevious.state(), "revision") == 2);
  // Failed staging is a failed save, not a new authoritative revision.
  fs::remove(NOTE4_DATA_DIR "/staged");
  fs::create_directory(NOTE4_DATA_DIR "/staged");
  assert(!verifyPrevious.commit(candidate.get(), 2, error));
  assert(number(verifyPrevious.state(), "revision") == 2);
  write("previous", "also invalid");
  Store corrupt;
  assert(!corrupt.init());
  assert(!corrupt.healthy);
  fs::remove_all(NOTE4_DATA_DIR);
  std::cout << "Production Store recovery, revision conflict and "
               "failed-staging tests passed\n";
}
