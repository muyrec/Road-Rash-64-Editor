// Shared by both back ends: power-of-two sizes and mipmaps made on the CPU.
static void levels(int w, int h, const uint8_t *px, bool mips, void (*put)(int, int, int, const uint8_t *)) {
    int W = 1, H = 1; while (W < w) W *= 2; while (H < h) H *= 2;
    std::vector<uint8_t> a(px, px + w * h * 4);
    if (W != w || H != h) { a.resize(W * H * 4); for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) memcpy(&a[(y * W + x) * 4], px + ((y * h / H) * w + x * w / W) * 4, 4); }
    for (int l = 0;; l++) {
        put(l, W, H, a.data()); if (!mips || (W == 1 && H == 1)) break;
        int nw = W > 1 ? W / 2 : 1, nh = H > 1 ? H / 2 : 1, sx = W / nw, sy = H / nh; std::vector<uint8_t> b(nw * nh * 4);
        for (int y = 0; y < nh; y++) for (int x = 0; x < nw; x++) { int s[4] = {0, 0, 0, 0}, wt = 0; for (int j = 0; j < sy; j++) for (int i = 0; i < sx; i++) { const uint8_t *p = &a[((y * sy + j) * W + x * sx + i) * 4]; int k = p[3] ? p[3] : 1; for (int c = 0; c < 3; c++) s[c] += p[c] * k; s[3] += p[3]; wt += k; } for (int c = 0; c < 3; c++) b[(y * nw + x) * 4 + c] = uint8_t(s[c] / wt); b[(y * nw + x) * 4 + 3] = uint8_t(s[3] / (sx * sy)); }
        a.swap(b); W = nw; H = nh;
    }
}
