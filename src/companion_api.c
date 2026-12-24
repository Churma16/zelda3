// Companion API (key CompanionApi): a small HTTP server on 127.0.0.1 for companion apps, such as
// a live map in a browser. It only reads the game: where Link is, his items and the progress.
//
//   GET /        a small live page (the demo companion)
//   GET /state   the state as JSON
//   GET /events  the state as a stream of server-sent events: one "data:" line each time it changes
//
// The main loop polls it once a frame, between frames, so it reads RAM that is whole and needs no
// threads. Sockets do not block. A client that cannot keep up with the stream is dropped.
#include "zelda_rtl.h"
#include "variables.h"
#include "modern.h"
#include "secrets.h"
#include "detailed_map.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32

void CompanionApi_Init(int port) {
  if (port)
    fprintf(stderr, "CompanionApi: not on Windows yet\n");
}
void CompanionApi_Poll(void) {}
void CompanionApi_Shutdown(void) {}

#else

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#ifdef MSG_NOSIGNAL
#define kApi_SendFlags MSG_NOSIGNAL  // Linux: a closed client must not stop the game with SIGPIPE
#else
#define kApi_SendFlags 0             // macOS: SO_NOSIGPIPE on each client
#endif

enum {
  kApi_Clients = 8,
  kApi_RequestMax = 2048,
  kApi_StateMax = 8192,
  kApi_ReadPolls = 600,   // a client that sends no whole request in this many frames is dropped
  kApi_PingPolls = 900,   // a stream gets a comment line this often, to find clients that left
};

typedef struct ApiClient {
  int fd;  // -1: free
  bool streaming;
  uint32 sent;  // a hash of the state the stream sent last
  int polls;
  int got;
  char request[kApi_RequestMax];
} ApiClient;

static int g_api_listen = -1;
static ApiClient g_api_clients[kApi_Clients];
static char g_api_state[kApi_StateMax];

typedef struct ApiOut {
  char *p;
  int n, cap;
} ApiOut;

static void Api_Put(ApiOut *o, const char *fmt, ...) {
  va_list va;
  va_start(va, fmt);
  int n = vsnprintf(o->p + o->n, o->cap - o->n, fmt, va);
  va_end(va);
  o->n = (n < 0 || o->n + n >= o->cap) ? o->cap - 1 : o->n + n;
}

static int Api_Bits(uint32 v) {
  int n = 0;
  for (; v; v &= v - 1)
    n++;
  return n;
}

static const char *Api_Bool(bool b) {
  return b ? "true" : "false";
}

// The state as JSON. Only things that change in play, so the stream sends nothing while the game
// stands still.
static void Api_BuildState(char *buf, int cap) {
  static const char *const kFacing[4] = { "up", "down", "left", "right" };
  static const char *const kBottles[9] = { "none", "mushroom", "empty", "red_potion", "green_potion",
                                           "blue_potion", "fairy", "bee", "good_bee" };
  ApiOut o = { buf, 0, cap };
  uint8 module = main_module_index, area = overworld_screen_index;
  bool in_game = module >= 6 && module != 0x14, indoors = player_is_indoors != 0;
  bool dark = indoors ? savegame_is_darkworld != 0 : (area & 0x40) && area < 0x80;
  int dungeon = indoors && cur_palace_index_x2 != 0xff ? cur_palace_index_x2 >> 1 : -1;
  if (dungeon >= kSecrets_Dungeons)
    dungeon = -1;
  Api_Put(&o, "{\"api\":1,\"in_game\":%s,\"module\":%d,\"submodule\":%d", Api_Bool(in_game), module, submodule_index);
  Api_Put(&o, ",\"world\":\"%s\",\"indoors\":%s,\"area\":%d,\"room\":%d", dark ? "dark" : "light",
          Api_Bool(indoors), indoors ? -1 : area, indoors ? dungeon_room_index : -1);
  if (dungeon >= 0)
    Api_Put(&o, ",\"dungeon\":\"%s\"", kDmap_DungeonNames[dungeon]);
  else
    Api_Put(&o, ",\"dungeon\":null");
  Api_Put(&o, ",\"link\":{\"x\":%d,\"y\":%d,\"facing\":\"%s\"}", link_x_coord, link_y_coord,
          kFacing[(link_direction_facing >> 1) & 3]);
  Api_Put(&o, ",\"health\":%d,\"health_max\":%d,\"heart_pieces\":%d,\"magic\":%d,\"magic_cost\":%d",
          link_health_current, link_health_capacity, link_heart_pieces, link_magic_power, link_magic_consumption);
  Api_Put(&o, ",\"rupees\":%d,\"bombs\":%d,\"arrows\":%d,\"keys\":%d", link_rupees_actual, link_item_bombs,
          link_num_arrows, link_num_keys == 0xff ? -1 : link_num_keys);
  Api_Put(&o, ",\"items\":{\"bow\":%d,\"boomerang\":%d,\"hookshot\":%d,\"mushroom\":%d,\"fire_rod\":%d,"
          "\"ice_rod\":%d,\"bombos\":%d,\"ether\":%d,\"quake\":%d,\"lamp\":%d,\"hammer\":%d,\"flute\":%d,"
          "\"net\":%d,\"book\":%d,\"somaria\":%d,\"byrna\":%d,\"cape\":%d,\"mirror\":%d,\"bottles\":[",
          link_item_bow, link_item_boomerang, link_item_hookshot, link_item_mushroom, link_item_fire_rod,
          link_item_ice_rod, link_item_bombos_medallion, link_item_ether_medallion, link_item_quake_medallion,
          link_item_torch, link_item_hammer, link_item_flute, link_item_bug_net, link_item_book_of_mudora,
          link_item_cane_somaria, link_item_cane_byrna, link_item_cape, link_item_mirror);
  for (int i = 0; i < 4; i++)
    Api_Put(&o, "%s\"%s\"", i ? "," : "", kBottles[link_bottle_info[i] < 9 ? link_bottle_info[i] : 0]);
  Api_Put(&o, "]},\"equipment\":{\"sword\":%d,\"shield\":%d,\"armor\":%d,\"gloves\":%d,\"boots\":%s,"
          "\"flippers\":%s,\"moon_pearl\":%s}", link_sword_type == 0xff ? 0 : link_sword_type, link_shield_type,
          link_armor, link_item_gloves, Api_Bool(link_item_boots), Api_Bool(link_item_flippers),
          Api_Bool(link_item_moon_pearl));
  Api_Put(&o, ",\"progress\":{\"stage\":%d,\"pendants\":%d,\"pendant_bits\":%d,\"crystals\":%d,\"crystal_bits\":%d}",
          sram_progress_indicator, Api_Bits(link_which_pendants & 7), link_which_pendants & 7,
          Api_Bits(link_has_crystals & 0x7f), link_has_crystals & 0x7f);
  Api_Put(&o, ",\"dungeons\":[");
  for (int d = 0; d < kSecrets_Dungeons; d++) {
    uint16 bit = kUpperBitmasks[d];
    Api_Put(&o, "%s{\"name\":\"%s\",\"map\":%s,\"compass\":%s,\"big_key\":%s}", d ? "," : "",
            kDmap_DungeonNames[d], Api_Bool(link_dungeon_map & bit), Api_Bool(link_compass & bit),
            Api_Bool(link_bigkey & bit));
  }
  int found = 0, total = Secrets_Count();
  for (int i = 0; i < total; i++)
    found += Secrets_IsFound(i);
  Api_Put(&o, "],\"secrets\":{\"found\":%d,\"total\":%d}}", found, total);
}

static const char kApi_Page[] =
  "<!doctype html><html><head><meta charset=\"utf-8\"><title>Zelda 3 companion</title>\n"
  "<style>body{font:14px system-ui,sans-serif;background:#111418;color:#e8e8e8;margin:24px}"
  "canvas{border:1px solid #445;max-width:100%;height:auto}"
  ".row{display:flex;flex-wrap:wrap;gap:24px;align-items:flex-start}"
  "td{padding:2px 10px 2px 0}h1{font-size:18px}.off{color:#888}</style></head><body>\n"
  "<h1>Zelda 3 companion</h1><div class=\"row\"><canvas id=\"map\" width=\"384\" height=\"384\"></canvas>\n"
  "<table id=\"info\"></table></div><p class=\"off\" id=\"status\">Waiting for the game&hellip;</p>\n"
  "<p class=\"off\">The state as JSON: <a href=\"/state\" style=\"color:#9bd\">/state</a>, "
  "live: <a href=\"/events\" style=\"color:#9bd\">/events</a></p>\n"
  "<script>\n"
  "const c=document.getElementById('map').getContext('2d'),info=document.getElementById('info'),"
  "st=document.getElementById('status');\n"
  "function draw(s){const W=384;c.fillStyle=s.world=='dark'?'#2a1d2a':'#1d2a1d';c.fillRect(0,0,W,W);"
  "c.strokeStyle='#ffffff22';for(let i=1;i<8;i++){c.beginPath();c.moveTo(i*W/8,0);c.lineTo(i*W/8,W);"
  "c.moveTo(0,i*W/8);c.lineTo(W,i*W/8);c.stroke();}\n"
  "if(s.in_game&&!s.indoors&&s.area<128){const x=(s.link.x+8)*W/4096,y=(s.link.y+12)*W/4096;"
  "c.fillStyle='#28a848';c.strokeStyle='#fff';c.lineWidth=2;c.beginPath();c.arc(x,y,6,0,7);c.fill();"
  "c.stroke();c.lineWidth=1;}\n"
  "const rows=[['World',s.world+(s.indoors?' (indoors)':'')],['Place',s.dungeon||(s.indoors?'room '+s.room:"
  "'area '+s.area)],['Hearts',(s.health/8)+' / '+(s.health_max/8)],['Magic',s.magic],['Rupees',s.rupees],"
  "['Bombs',s.bombs],['Arrows',s.arrows],['Pendants',s.progress.pendants],['Crystals',s.progress.crystals],"
  "['Secrets',s.secrets.found+' / '+s.secrets.total]];\n"
  "info.innerHTML=rows.map(r=>'<tr><td class=off>'+r[0]+'</td><td>'+r[1]+'</td></tr>').join('');}\n"
  "const es=new EventSource('/events');es.onmessage=e=>{st.textContent='Live';draw(JSON.parse(e.data));};"
  "es.onerror=()=>{st.textContent='The game is not running.';};\n"
  "</script></body></html>\n";

static void Api_Close(ApiClient *cl) {
  close(cl->fd);
  cl->fd = -1;
}

// Sends it all, or drops the client: a local client takes a few kB at once.
static bool Api_Send(ApiClient *cl, const char *data, int n) {
  while (n > 0) {
    ssize_t r = send(cl->fd, data, n, kApi_SendFlags);
    if (r <= 0) {
      Api_Close(cl);
      return false;
    }
    data += r, n -= (int)r;
  }
  return true;
}

static void Api_Reply(ApiClient *cl, const char *status, const char *type, const char *body, int len) {
  char head[256];
  int n = snprintf(head, sizeof(head),
                   "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %d\r\nCache-Control: no-store\r\n"
                   "Access-Control-Allow-Origin: *\r\nConnection: close\r\n\r\n", status, type, len);
  if (Api_Send(cl, head, n) && Api_Send(cl, body, len))
    Api_Close(cl);
}

static uint32 Api_Hash(const char *s) {  // FNV-1a
  uint32 h = 2166136261u;
  for (; *s; s++)
    h = (h ^ (uint8)*s) * 16777619u;
  return h;
}

// Sends the state in g_api_state, when it is not the one the client got last.
static void Api_SendEvent(ApiClient *cl, uint32 hash) {
  if (cl->sent == hash)
    return;
  cl->sent = hash;
  char head[] = "data: ";
  if (Api_Send(cl, head, sizeof(head) - 1) && Api_Send(cl, g_api_state, (int)strlen(g_api_state)))
    Api_Send(cl, "\n\n", 2);
}

static void Api_HandleRequest(ApiClient *cl) {
  char method[8], path[128];
  if (sscanf(cl->request, "%7s %127s", method, path) != 2) {
    Api_Reply(cl, "400 Bad Request", "text/plain", "Bad request\n", 12);
    return;
  }
  char *query = strchr(path, '?');
  if (query)
    *query = 0;
  if (strcmp(method, "GET") != 0) {
    Api_Reply(cl, "405 Method Not Allowed", "text/plain", "Only GET\n", 9);
  } else if (strcmp(path, "/") == 0) {
    Api_Reply(cl, "200 OK", "text/html; charset=utf-8", kApi_Page, sizeof(kApi_Page) - 1);
  } else if (strcmp(path, "/state") == 0) {
    Api_BuildState(g_api_state, sizeof(g_api_state));
    Api_Reply(cl, "200 OK", "application/json", g_api_state, (int)strlen(g_api_state));
  } else if (strcmp(path, "/events") == 0) {
    static const char kHead[] = "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-store\r\n"
                                "Access-Control-Allow-Origin: *\r\nConnection: keep-alive\r\n\r\nretry: 1000\n\n";
    if (!Api_Send(cl, kHead, sizeof(kHead) - 1))
      return;
    cl->streaming = true, cl->polls = 0, cl->sent = 0;
    Api_BuildState(g_api_state, sizeof(g_api_state));
    Api_SendEvent(cl, Api_Hash(g_api_state));  // the state now; then each change
  } else {
    Api_Reply(cl, "404 Not Found", "text/plain", "Not found\n", 10);
  }
}

void CompanionApi_Init(int port) {
  for (int i = 0; i < kApi_Clients; i++)
    g_api_clients[i].fd = -1;
  if (port <= 0)
    return;
  int fd = socket(AF_INET, SOCK_STREAM, 0), one = 1;
  struct sockaddr_in addr = { 0 };
  addr.sin_family = AF_INET;
  addr.sin_port = htons((uint16)port);
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);  // this computer only
  setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
  if (fd < 0 || bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0 || listen(fd, kApi_Clients) < 0 ||
      fcntl(fd, F_SETFL, O_NONBLOCK) < 0) {
    fprintf(stderr, "CompanionApi: cannot serve on 127.0.0.1:%d: %s\n", port, strerror(errno));
    if (fd >= 0)
      close(fd);
    return;
  }
  g_api_listen = fd;
  fprintf(stderr, "CompanionApi: http://127.0.0.1:%d/\n", port);
}

void CompanionApi_Poll(void) {
  if (g_api_listen < 0)
    return;
  int fd;
  while ((fd = accept(g_api_listen, NULL, NULL)) >= 0) {
    ApiClient *cl = NULL;
    for (int i = 0; i < kApi_Clients && !cl; i++)
      if (g_api_clients[i].fd < 0)
        cl = &g_api_clients[i];
    if (!cl || fcntl(fd, F_SETFL, O_NONBLOCK) < 0) {
      close(fd);  // full
      continue;
    }
#ifdef SO_NOSIGPIPE
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
#endif
    cl->fd = fd, cl->streaming = false, cl->polls = 0, cl->got = 0, cl->request[0] = 0;
  }
  bool any_stream = false;
  for (int i = 0; i < kApi_Clients; i++) {
    ApiClient *cl = &g_api_clients[i];
    if (cl->fd < 0)
      continue;
    cl->polls++;
    char tmp[256];
    ssize_t r = recv(cl->fd, cl->streaming ? tmp : cl->request + cl->got,
                     cl->streaming ? sizeof(tmp) : kApi_RequestMax - 1 - cl->got, 0);
    if (r == 0 || (r < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) {
      Api_Close(cl);  // the client left
      continue;
    }
    if (cl->streaming) {
      if (cl->polls % kApi_PingPolls == 0)
        Api_Send(cl, ": ping\n\n", 8);
      any_stream |= cl->fd >= 0;
      continue;
    }
    if (r > 0) {
      cl->got += (int)r;
      cl->request[cl->got] = 0;
    }
    if (strstr(cl->request, "\r\n\r\n") || strstr(cl->request, "\n\n"))
      Api_HandleRequest(cl);
    else if (cl->got >= kApi_RequestMax - 1)
      Api_Reply(cl, "413 Request Too Large", "text/plain", "Too large\n", 10);
    else if (cl->polls > kApi_ReadPolls)
      Api_Close(cl);
  }
  if (!any_stream)
    return;
  Api_BuildState(g_api_state, sizeof(g_api_state));
  uint32 hash = Api_Hash(g_api_state);
  for (int i = 0; i < kApi_Clients; i++)
    if (g_api_clients[i].fd >= 0 && g_api_clients[i].streaming)
      Api_SendEvent(&g_api_clients[i], hash);
}

void CompanionApi_Shutdown(void) {
  for (int i = 0; i < kApi_Clients; i++)
    if (g_api_clients[i].fd >= 0)
      Api_Close(&g_api_clients[i]);
  if (g_api_listen >= 0)
    close(g_api_listen);
  g_api_listen = -1;
}

#endif  // _WIN32
