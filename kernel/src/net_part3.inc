        } else {
            const char *m = "(no banner)";
            size_t i = 0; while (m[i] && i < outsz - 1) { out[i] = m[i]; i++; } out[i] = 0;
        }
    }
    return 0;
}
