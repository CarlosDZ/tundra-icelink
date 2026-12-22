#include "test.h"
#include "text.c"
#include "tormap.c"
#include "width.c"

static struct tormap m;

static int count(const unsigned char *pix, int n, unsigned char v) {
	int k = 0;
	for (int i = 0; i < n; i++)
		k += pix[i] == v;
	return k;
}

int main(void) {
	unsigned char head[24] = {'T', 'O', 'A', 2, 1, 0, 192, 0, 80, 0};
	int w, h;
	CHECK(tormap_size(head, sizeof(head), &w, &h) == 0 && w == 192 && h == 80,
	      "the size from the header of a toa");
	head[0] = 'X';
	CHECK(tormap_size(head, sizeof(head), &w, &h) < 0, "not a toa");
	head[0] = 'T';
	CHECK(tormap_size(head, 10, &w, &h) < 0, "a header cut short");

	m.w = 20;
	m.h = 10;
	CHECK(tormap_countries(&m, "de 10 2\nfr 9 3\nXX 1 1\nus 2 20\nes 1\nnl "
	                           "11 2 x\nau 18 8") == 3,
	      "the countries inside the map, and nothing else");
	int x, y;
	CHECK(tormap_point(&m, "de", &x, &y) == 0 && x == 10 && y == 2 &&
	          tormap_point(&m, "AU", &x, &y) == 0 && x == 18,
	      "a country by its code, in either case");
	CHECK(tormap_point(&m, "??", &x, &y) < 0 &&
	          tormap_point(&m, "us", &x, &y) < 0,
	      "an unknown one has no point");

	unsigned char pix[200] = {0};
	tormap_line(pix, 20, 10, 0, 0, 19, 0, 1);
	CHECK(count(pix, 200, 1) == 20, "a line, every pixel of it");
	memset(pix, 0, sizeof(pix));
	tormap_line(pix, 20, 10, 18, 9, 0, 0, 1);
	CHECK(pix[0] == 1 && pix[9 * 20 + 18] == 1 && count(pix, 200, 1) == 19,
	      "one backwards and steep");
	memset(pix, 0, sizeof(pix));
	tormap_dot(pix, 20, 10, 0, 0, 1, 2);
	CHECK(count(pix, 200, 2) == 4, "a dot cut by the edge");

	struct m_circ c = {.nhop = 3};
	snprintf(c.hop[0].cc, sizeof(c.hop[0].cc), "de");
	snprintf(c.hop[1].cc, sizeof(c.hop[1].cc), "??");
	snprintf(c.hop[2].cc, sizeof(c.hop[2].cc), "au");
	memset(pix, 0, sizeof(pix));
	uint32_t a = tormap_paint(&m, &c, pix);
	CHECK(pix[2 * 20 + 10] == 2 && pix[8 * 20 + 18] == 2 &&
	          pix[5 * 20 + 14] == 1,
	      "a circuit joins the relays it knows");
	snprintf(c.hop[2].cc, sizeof(c.hop[2].cc), "fr");
	memset(pix, 0, sizeof(pix));
	CHECK(tormap_paint(&m, &c, pix) != a, "another path, another serial");

	struct buf b = {0};
	buf_b64(&b, (const unsigned char *)"Man", 3);
	buf_b64(&b, (const unsigned char *)"Ma", 2);
	buf_b64(&b, (const unsigned char *)"M", 1);
	CHECK(b.n == 12 && !memcmp(b.s, "TWFuTWE=TQ==", 12), "base64");
	buf_free(&b);
	return test_summary();
}
