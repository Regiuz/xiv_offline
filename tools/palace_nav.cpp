// Offline nav check for f1c1: .nav byte 12 meshParams + .navmesh_cache tiles.
#ifndef DT_POLYREF64
#define DT_POLYREF64 1
#endif
#include "../server/Sapphire/src/common/Navi/NavMeshCacheIO.h"
#include "../server/Sapphire/src/common/Navi/NavPolicy.h"
#include "../server/Sapphire/src/xiv_offline/Palace.h"
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <vector>
using namespace Sapphire::Common::Navi;
namespace {
struct Anchor { float p[3]{}; dtPolyRef ref{}; bool ok{}; };
constexpr int kMax = 2048;
float dist3(const float* a, const float* b) {
  float x=a[0]-b[0], y=a[1]-b[1], z=a[2]-b[2]; return std::sqrt(x*x+y*y+z*z);
}
bool complete(dtStatus st, int n, const dtPolyRef* p, dtPolyRef end) {
  return !dtStatusFailed(st) && !dtStatusDetail(st, DT_PARTIAL_RESULT | DT_BUFFER_TOO_SMALL) &&
         n > 0 && p[n-1] == end;
}
void midpoint(const float* p, int n, float len, float* out) {
  out[0]=p[0]; out[1]=p[1]; out[2]=p[2];
  if(len <= 0.f) return;
  float half=len*0.5f, walked=0.f;
  for(int k=1;k<n;++k) {
    float seg=dist3(&p[(k-1)*3], &p[k*3]);
    if(walked+seg >= half && seg > 1e-6f) {
      float t=(half-walked)/seg;
      for(int c=0;c<3;++c) out[c]=p[(k-1)*3+c]+(p[k*3+c]-p[(k-1)*3+c])*t;
      return;
    }
    walked += seg;
  }
}
}
int main(int argc, char** argv) {
  if(argc == 2 && std::string(argv[1]) == "--floor") {
    namespace P = Sapphire::World::Palace;
    for(auto room : P::Rooms)
      std::printf("room %.3f %.3f %.3f\n", room.x, room.y, room.z);
    for(auto landing : P::Landings)
      std::printf("landing %.3f %.3f %.3f\n", landing.x, landing.y, landing.z);
    for(unsigned route = 0; route < P::RouteCount; ++route)
      for(unsigned site = 0; site < P::TrapSiteCount; ++site) {
        const auto pos = P::trapPosition(route, site);
        std::printf("trap %u %.3f %.3f %.3f\n", P::Routes[route][site / P::SitesPerRoom + 1], pos.x, pos.y, pos.z);
      }
    for(const auto& route : P::Routes) {
      std::printf("route");
      for(auto i : route) std::printf(" %d", i);
      std::printf("\n");
    }
    return 0;
  }
  const std::filesystem::path navPath = argc > 1 ? argv[1] : "f1c1.nav";
  const std::filesystem::path cachePath =
    argc > 2 ? std::filesystem::path(argv[2]) : getNavMeshCachePath(navPath);
  std::ifstream nav(navPath, std::ios::binary);
  nav.seekg(12);
  dtNavMeshParams params{};
  nav.read(reinterpret_cast<char*>(&params), sizeof(params));
  if(!nav) { std::fprintf(stderr, "failed to read meshParams from %s\n", navPath.string().c_str()); return 1; }
  dtNavMesh* mesh = dtAllocNavMesh();
  if(!mesh || dtStatusFailed(mesh->init(&params))) { std::fprintf(stderr, "dtNavMesh init failed\n"); return 1; }
  std::string error;
  if(!loadNavMeshCache(cachePath, mesh, &error)) {
    std::fprintf(stderr, "failed to load %s: %s\n", cachePath.string().c_str(), error.c_str());
    dtFreeNavMesh(mesh); return 1;
  }
  dtNavMeshQuery* query = dtAllocNavMeshQuery();
  if(!query || dtStatusFailed(query->init(mesh, kMax)))
  { std::fprintf(stderr, "dtNavMeshQuery init failed\n"); if(query) dtFreeNavMeshQuery(query); dtFreeNavMesh(mesh); return 1; }
  const dtQueryFilter filter = queryFilter(Query::Walk);
  const float ext[3] = { 20.f, 20.f, 20.f };
  std::vector<Anchor> anchors;
  for(float x, y, z; std::scanf("%f %f %f", &x, &y, &z) == 3;) {
    Anchor a;
    const float in[3] = { x, y, z };
    a.ok = dtStatusSucceed(query->findNearestPoly(in, ext, &filter, &a.ref, a.p)) &&
           a.ref != 0 && mesh->isValidPolyRef(a.ref);
    anchors.push_back(a);
  }
  for(size_t i=0;i<anchors.size();++i) {
    const auto& a = anchors[i];
    if(a.ok) std::printf("anchor %zu %.3f %.3f %.3f\n", i, a.p[0], a.p[1], a.p[2]);
    else std::printf("anchor %zu none\n", i);
  }
  for(size_t i=0;i<anchors.size();++i) {
    const auto& a = anchors[i]; if(!a.ok) continue;
    for(size_t j=i+1;j<anchors.size();++j) {
      const auto& b = anchors[j]; if(!b.ok) continue;
      float hx=b.p[0]-a.p[0], hz=b.p[2]-a.p[2], sep=std::sqrt(hx*hx+hz*hz);
      // Include short in-room paths from guard anchors to trap sites.
      if(sep < 0.01f || sep > 78.f || dist3(a.p, b.p) >= 95.f) continue;
      dtPolyRef corridor[kMax]; int np=0;
      dtStatus st=query->findPath(a.ref, b.ref, a.p, b.p, &filter, corridor, &np, kMax);
      if(!complete(st, np, corridor, b.ref)) continue;
      float sp[kMax*3]; unsigned char flags[kMax]; dtPolyRef refs[kMax]; int ns=0;
      st=query->findStraightPath(a.p, b.p, corridor, np, sp, flags, refs, &ns, kMax);
      if(dtStatusFailed(st)||dtStatusDetail(st,DT_PARTIAL_RESULT|DT_BUFFER_TOO_SMALL)||ns<2||
         !(flags[ns-1]&DT_STRAIGHTPATH_END)) continue;
      float len=0; for(int k=1;k<ns;++k) len+=dist3(&sp[(k-1)*3], &sp[k*3]);
      if(len >= 95.f || (sep < 10.f && len > 9.f)) continue;
      float mid[3]; midpoint(sp, ns, len, mid);
      std::printf("pair %zu %zu sep %.3f len %.3f mid %.3f %.3f %.3f\n",
                  i, j, sep, len, mid[0], mid[1], mid[2]);
    }
  }
  dtFreeNavMeshQuery(query); dtFreeNavMesh(mesh);
  return 0;
}
