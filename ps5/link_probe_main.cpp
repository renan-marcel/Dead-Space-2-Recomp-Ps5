extern "C" long ds2_ps5_probe_direct_memory_size();

int main() {
  return ds2_ps5_probe_direct_memory_size() < 0 ? 1 : 0;
}
