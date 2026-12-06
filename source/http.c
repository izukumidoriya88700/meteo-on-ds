#include "common.h"
#include "http.h"
#include <dswifi9.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <netinet/in.h>
#include <netdb.h>
#include <unistd.h>
#include <errno.h>
#include <sys/time.h>

#define HTTP_TIMEOUT_S 12

static int waitFor(int sock, bool writeMode, int timeoutS) {
	fd_set fds;
	FD_ZERO(&fds);
	FD_SET(sock, &fds);
	struct timeval tv = { timeoutS, 0 };
	int r = select(sock + 1, writeMode ? NULL : &fds, writeMode ? &fds : NULL, NULL, &tv);
	return r > 0;
}

int httpGet(const char* host, const char* path, char* out, int outSize) {
	struct hostent* he = gethostbyname(host);
	if (!he || !he->h_addr_list[0]) return -1;

	int sock = socket(AF_INET, SOCK_STREAM, 0);
	if (sock < 0) return -1;

	int nonblock = 1;
	ioctl(sock, FIONBIO, &nonblock);

	struct sockaddr_in sain;
	memset(&sain, 0, sizeof(sain));
	sain.sin_family = AF_INET;
	sain.sin_port = htons(80);
	sain.sin_addr.s_addr = *(unsigned long*)he->h_addr_list[0];

	int rc = connect(sock, (struct sockaddr*)&sain, sizeof(sain));
	if (rc < 0) {
		if (!waitFor(sock, true, HTTP_TIMEOUT_S)) { closesocket(sock); return -1; }
		int err = 0;
		socklen_t len = sizeof(err);
		getsockopt(sock, SOL_SOCKET, SO_ERROR, &err, &len);
		if (err != 0) { closesocket(sock); return -1; }
	}

	nonblock = 0;
	ioctl(sock, FIONBIO, &nonblock);

	struct timeval tv = { HTTP_TIMEOUT_S, 0 };
	setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
	setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

	char req[1024];
	int rl = snprintf(req, sizeof(req),
		"GET %s HTTP/1.1\r\n"
		"Host: %s\r\n"
		"User-Agent: MeteoDS/1.0\r\n"
		"Accept: */*\r\n"
		"Connection: close\r\n"
		"\r\n", path, host);
	if (send(sock, req, rl, 0) != rl) { closesocket(sock); return -1; }

	int total = 0;
	for (;;) {
		if (!waitFor(sock, false, HTTP_TIMEOUT_S)) break;
		int n = recv(sock, out + total, outSize - total - 1, 0);
		if (n <= 0) break;
		total += n;
		if (total >= outSize - 1) break;
	}
	closesocket(sock);
	out[total] = 0;
	if (total <= 0) return -1;

	// strip headers
	char* body = strstr(out, "\r\n\r\n");
	if (!body) return -1;
	body += 4;

	bool chunked = (strncasecmp(out, "HTTP", 4) == 0) && (strstr(out, "hunked") != NULL);
	if (chunked) {
		// de-chunk in place
		char* w = out;
		char* p = body;
		while (*p) {
			long sz = strtol(p, &p, 16);
			if (sz <= 0) break;
			while (*p == '\r' || *p == '\n') p++;
			if (p + sz > out + total) sz = out + total - p;
			memmove(w, p, sz);
			w += sz;
			p += sz;
			while (*p == '\r' || *p == '\n') p++;
		}
		*w = 0;
		return w - out;
	}

	memmove(out, body, out + total - body + 1);
	return (int)strlen(out);
}
