#define _CRT_SECURE_NO_WARNINGS
#define GLUT_DISABLE_ATEXIT_HACK
#define STB_IMAGE_IMPLEMENTATION
#include <stdlib.h>
#include "GLUT.H"
#include <string.h>
#include <math.h>
#include <vector>
#include <algorithm>
#include <fstream>
#include <sstream>
#include <iostream>
#include <unordered_map>
#include "stb_image.h"
using namespace std;
const float EPSILON = 0.005f;
const int MAX_RAY_DEPTH = 3;
struct Vec2 {
    float u, v;
    Vec2(float u = 0, float v = 0) : u(u), v(v) {}
};
struct Vec3 {
    float x, y, z;
    Vec3(float x = 0, float y = 0, float z = 0) : x(x), y(y), z(z) {}
    Vec3 operator+(const Vec3& o) const { 
        return Vec3(x + o.x, y + o.y, z + o.z);
    }
    Vec3 operator-(const Vec3& o) const {
        return Vec3(x - o.x, y - o.y, z - o.z); 
    }
    Vec3 operator-() const {
        return Vec3(-x, -y, -z);
    }
    Vec3 operator*(float s) const { 
        return Vec3(x * s, y * s, z * s);
    }
    friend Vec3 operator*(float s, const Vec3& v) {
        return Vec3(v.x * s, v.y * s, v.z * s);
    }
    Vec3 operator*(const Vec3& o) const { 
        return Vec3(x * o.x, y * o.y, z * o.z); 
    }
    float dot(const Vec3& o) const { 
        return x * o.x + y * o.y + z * o.z;
    }
    Vec3 cross(const Vec3& o) const { 
        return Vec3(y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x); 
    }
    float length() const {
        return sqrt(x * x + y * y + z * z); 
    }
    Vec3 normalize() const { 
        float l = length(); 
        return l > 1e-5 ? Vec3(x / l, y / l, z / l) : Vec3(0, 0, 1); 
    }
};
struct Ray {
    Vec3 origin, direction;
    Ray(const Vec3& o, const Vec3& d) : origin(o), direction(d.normalize()) {}
};

struct Material {
    string name;
    Vec3 ambient, diffuse;
    float opacity = 1.0f;
    unsigned char* textureData = nullptr;
    int texW, texH, texCh;
    Material() : ambient(0.2f, 0.2f, 0.2f), diffuse(0.8f, 0.8f, 0.8f), texW(0), texH(0), texCh(0) {}
    Vec3 sample(float u, float v) const {
        if (!textureData || texW <= 0 || texH <= 0) return diffuse;
        float u_c = u - floor(u);
        float v_c = v - floor(v);
        int x = (int)(u_c * (texW - 1));
        int y = (int)((1.0f - v_c) * (texH - 1));
        int idx = (y * texW + x) * texCh;
        return Vec3(textureData[idx] / 255.0f, textureData[idx + 1] / 255.0f, textureData[idx + 2] / 255.0f);
    }
};

struct Triangle {
    Vec3 v0, v1, v2, n0, n1, n2;
    Vec2 uv0, uv1, uv2;
    const Material* material = nullptr;
    Triangle(Vec3 a, Vec3 b, Vec3 c, Vec3 na, Vec3 nb, Vec3 nc, Vec2 ta, Vec2 tb, Vec2 tc, const Material* mat)
        : v0(a), v1(b), v2(c), n0(na), n1(nb), n2(nc), uv0(ta), uv1(tb), uv2(tc), material(mat) {
    }

    bool intersect(const Ray& ray, float& t, float& u, float& v) const {
        Vec3 e1 = v1 - v0;
        Vec3 e2 = v2 - v0;
        Vec3 h = ray.direction.cross(e2);
        float a = e1.dot(h);
        if (a > -1e-6 && a < 1e-6) return false;
        float f = 1.0f / a;
        Vec3 s = ray.origin - v0;
        u = f * s.dot(h);
        if (u < 0.0f || u > 1.0f) return false;
        Vec3 q = s.cross(e1);
        v = f * ray.direction.dot(q);
        if (v < 0.0f || u + v > 1.0f) return false;
        t = f * e2.dot(q);
        return t > 0.001f;
    }
};

struct Mesh {
    vector<Triangle> triangles;
    vector<Material> materials;
    unordered_map<string, int> materialIndexMap;
    void addTriangle(Vec3 v0, Vec3 v1, Vec3 v2, Vec3 n0, Vec3 n1, Vec3 n2, Vec2 uv0, Vec2 uv1, Vec2 uv2, const Material* mat) {
        triangles.emplace_back(v0, v1, v2, n0, n1, n2, uv0, uv1, uv2, mat);
    }
    void applyOffset(Vec3 offset) {
        for (auto& tri : triangles) { 
        tri.v0 = tri.v0 + offset;
        tri.v1 = tri.v1 + offset; 
        tri.v2 = tri.v2 + offset;
        }
    }
};

// --- 全局变量 ---
int WIN_W = 400, WIN_H = 300;
Vec3 BG_COLOR(0.945f, 0.620f, 0.612f), lightPos(-70.0f, 110.0f, -60.0f), camPos(0.0f, 4.0f, -12.0f);
vector<Vec3> colorBuffer;
Mesh meshA, meshB, meshPlain;

//计算折射向量 (Snell's Law)
Vec3 refract(const Vec3& I, const Vec3& N, float ior) {
    float cosi = max(-1.0f, min(1.0f, I.dot(N)));
    float etai = 1, etat = ior;
    Vec3 n = N;
    if (cosi < 0) { 
        cosi = -cosi;
    }
    else {
        swap(etai, etat); 
        n = -N;
    }
    float eta = etai / etat;
    float k = 1 - eta * eta * (1 - cosi * cosi);
    return k < 0 ? Vec3(0, 0, 0) : eta * I + (eta * cosi - sqrtf(k)) * n;
}
class RayTracer {
    vector<Mesh*> meshes;
public:
    void addMesh(Mesh& m) { meshes.push_back(&m); }

    bool findHit(const Ray& ray, float& tNear, Vec3& norm, Vec2& uv, const Material*& mat) {
        tNear = 1e20f; bool hit = false;
        for (auto m : meshes) {
            for (const auto& tri : m->triangles) {
                float t, u, v;
                if (tri.intersect(ray, t, u, v) && t < tNear) {
                    tNear = t; hit = true;
                    float w = 1.0f - u - v;
                    norm = (tri.n0 * w + tri.n1 * u + tri.n2 * v).normalize();
                    uv = Vec2(tri.uv0.u * w + tri.uv1.u * u + tri.uv2.u * v, tri.uv0.v * w + tri.uv1.v * u + tri.uv2.v * v);
                    mat = tri.material;
                }
            }
        }
        return hit;
    }

    Vec3 trace(const Ray& ray, int depth) {
        if (depth >= MAX_RAY_DEPTH) return BG_COLOR;
        float t; Vec3 n; Vec2 uv; const Material* mat = nullptr;
        if (!findHit(ray, t, n, uv, mat)) return BG_COLOR;
        Vec3 hitP = ray.origin + ray.direction * t;
        Vec3 vDir = (camPos - hitP).normalize(); //视线方向
        Vec3 lDir = (lightPos - hitP).normalize(); //灯光方向
        //阴影计算
        float shadow = 1.0f;
        Ray shadowRay(hitP + n * EPSILON, lDir);
        float st; 
        Vec3 sn; 
        Vec2 suv; 
        const Material* smat;
        if (findHit(shadowRay, st, sn, suv, smat) && st < (lightPos - hitP).length()) {
            if (smat->opacity > 0.5f) shadow = 0.4f;
        }
        //基础着色与高光
        Vec3 tex = mat->sample(uv.u, uv.v);
        float diff = max(n.dot(lDir), 0.0f) * shadow;
        //增加镜面高光 (可以让球体产生反光点)
        Vec3 hDir = (lDir + vDir).normalize();
        float spec = pow(max(n.dot(hDir), 0.0f), 64.0f) * shadow;
        Vec3 specularCol = Vec3(1, 1, 1) * spec; // 白色高光
        Vec3 color = tex * (mat->ambient + mat->diffuse * diff) + specularCol;
        //透明与折射逻辑
        float op = mat->opacity;
        //检查材质名是否包含 transparent (忽略大小写，并且建议手动在OBJ/MTL确认)
        if (mat->name.find("transparent") != string::npos || mat->name.find("Glass") != string::npos) {
            op = 0.2f; //强制给透明度
        }
        if (op < 1.0f) {
            //使用物理折射
            Vec3 refrDir = refract(ray.direction, n, 1.5f); //1.5 是玻璃折射率
            if (refrDir.length() > 0) {
                Ray refrRay(hitP - n * EPSILON, refrDir);
                Vec3 refrCol = trace(refrRay, depth + 1);
                //混合：透明度越低，折射光占比越高
                color = color * op + refrCol * (1.0f - op);
            }
        }
        return color;
    }

    void render() {
        float asp = (float)WIN_W / WIN_H, hH = tan(30.0f * 3.14159f / 180.0f), hW = asp * hH;
        cout << "[RayTracing Started] Resolution: " << WIN_W << "x" << WIN_H << endl;
        for (int y = 0; y < WIN_H; y++) {
            //进度显示逻辑
            float progress = (float)(y + 1) / WIN_H * 100.0f;
            printf("\rRendering Progress: [%-20s] %.1f%%", string((int)progress / 5, '=').c_str(), progress);
            fflush(stdout);
            for (int x = 0; x < WIN_W; x++) {
                float px = (2.0f * (x + 0.5f) / WIN_W - 1.0f) * hW;
                float py = (1.0f - 2.0f * (y + 0.5f) / WIN_H) * hH;
                colorBuffer[y * WIN_W + x] = trace(Ray(camPos, Vec3(px, py, 1.0f)), 0);
            }
        }
        cout << "\n[Done] Rendering complete!" << endl;
    }
};

class Loader {
public:
    static void loadMTL(string path, Mesh& mesh) {
        ifstream f(path); if (!f) return;
        string line; Material* c = nullptr;
        while (getline(f, line)) {
            stringstream ss(line); string p; ss >> p;
            if (p == "newmtl") {
                string n; ss >> n; mesh.materials.push_back(Material());
                c = &mesh.materials.back(); c->name = n;
                mesh.materialIndexMap[n] = (int)mesh.materials.size() - 1;
            }
            else if (c && p == "Kd") ss >> c->diffuse.x >> c->diffuse.y >> c->diffuse.z;
            else if (c && p == "d") ss >> c->opacity;
            else if (c && p == "map_Kd") {
                string tPath; ss >> tPath;
                size_t last = path.find_last_of("/\\");
                string full = (last != string::npos ? path.substr(0, last + 1) : "") + tPath;
                c->textureData = stbi_load(full.c_str(), &c->texW, &c->texH, &c->texCh, 0);
            }
        }
    }
    static void loadOBJ(string path, Mesh& mesh) {
        ifstream f(path);
        if (!f) { cout << "无法打开OBJ: " << path << endl; return; }

        vector<Vec3> ps, ns; vector<Vec2> ts; string line;
        const Material* mat = nullptr;

        //如果OBJ没定义材质，先给它一个默认材质
        if (mesh.materials.empty()) {
            Material defaultMat;
            defaultMat.name = "default";
            mesh.materials.push_back(defaultMat);
            mesh.materialIndexMap["default"] = 0;
        }
        mat = &mesh.materials[0]; //默认先指向第一个材质

        while (getline(f, line)) {
            stringstream ss(line); string t; ss >> t;
            if (t == "v") { Vec3 v; ss >> v.x >> v.y >> v.z; ps.push_back(v); }
            else if (t == "vn") { Vec3 v; ss >> v.x >> v.y >> v.z; ns.push_back(v.normalize()); }
            else if (t == "vt") { Vec2 v; ss >> v.u >> v.v; ts.push_back(v); }
            else if (t == "usemtl") {
                string n; ss >> n;
                if (mesh.materialIndexMap.count(n)) {
                    mat = &mesh.materials[mesh.materialIndexMap[n]];
                }
                else {
                    cout << "警告: 找不到材质定义 " << n << "，使用默认材质。" << endl;
                }
            }
            else if (t == "f") {
                //不再执行 if(!mat) continue; 
                vector<int> vi, ti, ni; string tok;
                while (ss >> tok) {
                    size_t s1 = tok.find('/'), s2 = tok.find('/', s1 + 1);
                    vi.push_back(stoi(tok.substr(0, s1)) - 1);
                    ti.push_back((s1 != string::npos && s2 != s1 + 1) ? stoi(tok.substr(s1 + 1, s2 - s1 - 1)) - 1 : -1);
                    ni.push_back(s2 != string::npos ? stoi(tok.substr(s2 + 1)) - 1 : -1);
                }
                for (int i = 1; i + 1 < (int)vi.size(); i++)
                    mesh.addTriangle(ps[vi[0]], ps[vi[i]], ps[vi[i + 1]],
                        (ni[0] >= 0 ? ns[ni[0]] : Vec3(0, 1, 0)),
                        (ni[i] >= 0 ? ns[ni[i]] : Vec3(0, 1, 0)),
                        (ni[i + 1] >= 0 ? ns[ni[i + 1]] : Vec3(0, 1, 0)),
                        (ti[0] >= 0 ? ts[ti[0]] : Vec2()),
                        (ti[i] >= 0 ? ts[ti[i]] : Vec2()),
                        (ti[i + 1] >= 0 ? ts[ti[i + 1]] : Vec2()), mat);
            }
        }
        cout << "OBJ加载尝试结束，最终面数: " << mesh.triangles.size() << endl;
    }
};

void display() {
    glClear(GL_COLOR_BUFFER_BIT);
    glDrawPixels(WIN_W, WIN_H, GL_RGB, GL_FLOAT, colorBuffer.data());
    glutSwapBuffers();
}

int main(int argc, char** argv) {
    //1.加载模型
    Loader::loadMTL("C:/Users/ASUS/Desktop/计图大作业/地中海finallll - 副本.mtl", meshA);
    Loader::loadOBJ("C:/Users/ASUS/Desktop/计图大作业/地中海finallll - 副本.obj", meshA);
    Loader::loadMTL("C:/Users/ASUS/Desktop/计图大作业/transparent.mtl", meshB);
    Loader::loadOBJ("C:/Users/ASUS/Desktop/计图大作业/transparent.obj", meshB);
    if (!meshB.materials.empty()) {
        //强制把第一个材质的名字改成包含 "transparent"
        meshB.materials[0].name = "transparent_ball";
        meshB.materials[0].opacity = 0.2f;
    }
    meshB.applyOffset(Vec3(0.3578f, 1.576f, -0.54221f));
    //加载完 meshB 后 
    cout << "MeshB (球) 面数: " << meshB.triangles.size() << endl;
    if (meshB.triangles.size() > 0) {
        Vec3 v = meshB.triangles[0].v0;
        cout << "球的第一个顶点坐标: " << v.x << ", " << v.y << ", " << v.z << endl;
    }
    Loader::loadMTL("C:/Users/ASUS/Desktop/计图大作业/ground.mtl", meshPlain);
    Loader::loadOBJ("C:/Users/ASUS/Desktop/计图大作业/ground.obj", meshPlain);

    //2.地面贴图手动加载
    if (!meshPlain.materials.empty()) {
        meshPlain.materials[0].textureData = stbi_load("C:/Users/ASUS/Desktop/计图大作业/ground.jpg",
            &meshPlain.materials[0].texW, &meshPlain.materials[0].texH, &meshPlain.materials[0].texCh, 0);
        for (auto& tri : meshPlain.triangles) {
            tri.uv0.u *= 10.0f; tri.uv0.v *= 10.0f;
            tri.uv1.u *= 10.0f; tri.uv1.v *= 10.0f;
            tri.uv2.u *= 10.0f; tri.uv2.v *= 10.0f;
        }
    }
    colorBuffer.assign(WIN_W * WIN_H, BG_COLOR);
    RayTracer tracer;
    tracer.addMesh(meshA); tracer.addMesh(meshB); tracer.addMesh(meshPlain);
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB);
    glutInitWindowSize(WIN_W, WIN_H);
    glutCreateWindow("RayTracer Progress Mode");
    tracer.render();
    glutDisplayFunc(display);
    glutMainLoop();

    return 0;
}
