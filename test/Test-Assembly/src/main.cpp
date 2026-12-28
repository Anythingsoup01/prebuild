#ifdef HAS_ASSEMBLY
extern "C" int from_nasm();
extern "C" int from_plain();
extern "C" int from_preprocessed();
extern "C" int from_only();

int main() {
  const bool ok = from_nasm() == 1 && from_plain() == 2 && from_preprocessed() == 3 && from_only() == 4;
  return ok ? 0 : 1;
}
#else
int main() { return 0; }
#endif
