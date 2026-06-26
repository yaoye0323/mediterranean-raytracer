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

const float PI = 3.14159265358979323846f;
//主要用于uv纹理坐标
struct Vec2 {
    float u, v;
    Vec2(float u = 0, float v = 0) : u(u), v(v) {}
    Vec2 operator+(const Vec2& o) const { //向量加
        return Vec2(u + o.u, v + o.v);
    }
    Vec2 operator*(float s) const {//向量乘
        return Vec2(u * s, v * s);
    }
};
//向量计算函数结构
struct Vec3 {
    float x, y, z;
    Vec3(float x = 0, float y = 0, float z = 0) : x(x), y(y), z(z) {}
    Vec3 operator+(const Vec3& o) const {
        return Vec3(x + o.x, y + o.y, z + o.z);
    }
    Vec3 operator-(const Vec3& o) const {
        return Vec3(x - o.x, y - o.y, z - o.z);
    }
    Vec3 operator*(float s) const {
        return Vec3(x * s, y * s, z * s);
    }
    Vec3 mult(const Vec3& o) const { //颜色混合
        return Vec3(x * o.x, y * o.y, z * o.z);
    }
    float dot(const Vec3& o) const { //点乘
        return x * o.x + y * o.y + z * o.z;
    }
    static Vec3 reflect(const Vec3& L, const Vec3& N) {//用于高光计算的反射向量
        return N * (2.0f * N.dot(L)) - L;
    }
    Vec3 normalize() const {//向量归一化
        float l = sqrt(x * x + y * y + z * z);
        return l > 0.00001f ? Vec3(x / l, y / l, z / l) : *this;
    }
};
//材质结构体定义
struct Material {
    string name;
    Vec3 ambient, diffuse, specular;//环境光 漫反射 高光颜色
    float shininess;//高光系数
    string texturePath;
    unsigned char* textureData = nullptr;
    int texW, texH, texCh;//纹理宽度 纹理高度 纹理通道数

    Material() : ambient(0.2f, 0.2f, 0.2f), diffuse(0.8f, 0.8f, 0.8f), specular(0.5f, 0.5f, 0.5f), shininess(100.0f), texW(0), texH(0) {}

    Vec3 sample(float u, float v) const {//纹理采样函数，输入uv，返回rbg
        if (!textureData || texW <= 0 || texH <= 0) return diffuse;//无贴图返回漫反射色
        float u_clamped = u - floor(u);
        float v_clamped = v - floor(v);//映射到（0，1），取小数部分，实现重复贴图
        int x = (int)(u_clamped * (texW - 1));
        int y = (int)((1.0f - v_clamped) * (texH - 1));//1-v:纹理坐标v：左下是 0，图片数组：左上是 0
        x = max(0, min(x, texW - 1));
        y = max(0, min(y, texH - 1));//放越界
        long long idx = ((long long)y * texW + x) * texCh;
        float r = textureData[idx] / 255.0f;
        float g = textureData[idx + 1] / 255.0f;
        float b = textureData[idx + 2] / 255.0f;
        return Vec3(r, g, b);
    }
};
//顶点
struct Vertex { //顶点属性
    Vec3 pos, normal; //坐标 法线
    Vec2 uv;
};
//材质
struct MaterialGroup { //材质
    string materialName;
    int startIndex, indexCount;
};
//缓冲区
struct Mesh {
    vector<Vertex> vertices;
    vector<unsigned int> indices;
    vector<Material> materials;
    vector<MaterialGroup> materialGroups;
    unordered_map<string, int> materialIndexMap;
} meshA, meshB, meshPlain;

//全局变量们
float rotX = 15.0f, rotY = 180.0f;
float cameraZ = -45.0f;
float objRotY = 0.0f; // 专门用于物体自转的角度

//权重设置
float texture_weight = 0.7f;
float light_weight = 0.15f;

Vec3 meshB_offset(0.3578f, 1.576f, -0.54221f);
Vec3 meshPlain_offset(0.0f, 0.0f, 0.0f);

int WIN_W = 1600, WIN_H = 1200;
vector<float> zBuffer;//深度缓冲
vector<Vec3> colorBuffer;//颜色缓冲
const int SHADOW_RES = 8192;//贴图分辨率
vector<float> shadowBuffer1, shadowBuffer2, shadowBuffer3;//阴影缓冲

const Vec3 BG_COLOR(0.945f, 0.620f, 0.612f);
//光源位置 颜色
Vec3 lightPos1(-70.0f, 110.0f, -60.0f); // 缩短距离，提高高度
Vec3 lightColor1(1.0f, 1.0f, 1.0f);

Vec3 lightPos2(80.0f, 50.0f, 50.0f);
Vec3 lightColor2(0.0f, 0.0f, 0.0f);

Vec3 lightPos3(0.0f, 30.0f, 0.0f);
Vec3 lightColor3(0.0f, 0.0f, 0.0f);

bool light1On = true;

Vec3 viewPos(0, 0, 0);
float globalLightIntensity = 1.0f;
float ambientFactor = 0.15f;//环境光系数

enum CameraMode { FPS };
CameraMode cameraMode = FPS;
Vec3 camPos(0.0f, 4.0f, -12.0f);
float camYaw = 3.14f;//视点与y轴夹角
float camPitch = 0.0f;//视点与x轴夹角


//世界坐标到光源坐标
Vec3 worldToShadowSpace(Vec3 worldP, Vec3 lightP, int res) {//确认灯光阴影空间
    Vec3 relP = worldP - lightP;//灯为原点坐标
    float dist = sqrt(relP.x * relP.x + relP.y * relP.y + relP.z * relP.z);
    //以光源为中心，归一化
    float projX = relP.x / (dist * 1.2f);//1.2缩小投影范围，防止 projX / projY 超过 [-1,1]
    float projY = relP.y / (dist * 1.2f);
    return Vec3((projX + 1.0f) * 0.5f * res, //（-1，1）->(0,1)再*分辨率
        (1.0f - projY) * 0.5f * res, dist);
}
//加载模型及其材质
class Loader {//导入obj mtl类
public:
    static bool loadMTL(string path, Mesh& mesh) {
        ifstream file(path); if (!file.is_open()) return false;
        string line; Material* cur = nullptr;
        while (getline(file, line)) {
            stringstream ss(line);
            string p;
            ss >> p;
            if (p == "newmtl") {
                string n;
                ss >> n;
                mesh.materials.push_back(Material());
                cur = &mesh.materials.back();
                cur->name = n;
                mesh.materialIndexMap[n] = (int)mesh.materials.size() - 1;
            }
            else if (cur && p == "Ka") //环境光
                ss >> cur->ambient.x >> cur->ambient.y >> cur->ambient.z;
            else if (cur && p == "Kd")//漫反射
                ss >> cur->diffuse.x >> cur->diffuse.y >> cur->diffuse.z;
            else if (cur && p == "Ks") //高光系数
                ss >> cur->specular.x >> cur->specular.y >> cur->specular.z;
            else if (cur && p == "Ns")//粗糙度
                ss >> cur->shininess;
            else if (cur && p == "map_Kd") {
                ss >> cur->texturePath;
                cur->textureData = stbi_load(cur->texturePath.c_str(), &cur->texW, &cur->texH, &cur->texCh, 0);
            }
        }
        return true;
    }

    static void loadOBJ(string path, Mesh& mesh) {//obj模型加载
        ifstream file(path);
        if (!file.is_open()) return;
        vector<Vec3> p, n;
        vector<Vec2> t;
        string line, curM = "default";
        while (getline(file, line)) {
            stringstream ss(line);
            string type;
            ss >> type;
            if (type == "v") { //几何顶点
                Vec3 v;
                ss >> v.x >> v.y >> v.z;
                p.push_back(v);
            }
            else if (type == "vn") { //法线
                Vec3 vn; ss >> vn.x >> vn.y >> vn.z;
                n.push_back(vn);
            }
            else if (type == "vt") {//uv
                Vec2 vt;
                ss >> vt.u >> vt.v;
                t.push_back(vt);
            }
            else if (type == "usemtl") { //材质球
                ss >> curM;
            }
            else if (type == "f") {//解析面
                vector<int> fv, fn, ft;
                string s;
                while (ss >> s) {
                    int vi, ti = -1, ni = -1;
                    size_t slash1 = s.find('/'), slash2 = s.find('/', slash1 + 1);
                    vi = stoi(s.substr(0, slash1)) - 1;
                    if (slash1 != string::npos && slash2 != slash1 + 1)
                        ti = stoi(s.substr(slash1 + 1, slash2 - slash1 - 1)) - 1;
                    if (slash2 != string::npos)
                        ni = stoi(s.substr(slash2 + 1)) - 1;
                    fv.push_back(vi);
                    ft.push_back(ti);
                    fn.push_back(ni);
                }
                //三角拆分（ai）
                MaterialGroup* g = (mesh.materialGroups.empty() || mesh.materialGroups.back().materialName != curM) ? nullptr : &mesh.materialGroups.back();
                if (!g) {
                    mesh.materialGroups.push_back({ curM, (int)mesh.indices.size(), 0 });
                    g = &mesh.materialGroups.back();
                }
                for (int i = 1; i + 1 < (int)fv.size(); i++) {
                    int idx[3] = { 0, i, i + 1 };
                    for (int k = 0; k < 3; k++) {
                        mesh.indices.push_back((unsigned int)mesh.vertices.size());
                        Vertex v; v.pos = p[fv[idx[k]]];
                        v.normal = (fn[idx[k]] >= 0 ? n[fn[idx[k]]] : Vec3(0, 1, 0));
                        v.uv = (ft[idx[k]] >= 0 ? t[ft[idx[k]]] : Vec2(0, 0));
                        mesh.vertices.push_back(v);
                        g->indexCount++;
                    }
                }
            }
        }
        if (mesh.materials.empty()) {//防止程序在没有任何材质数据时去访问内存。
            Material def;
            def.name = "default";
            def.diffuse = Vec3(0.6f, 0.6f, 0.6f); // 默认灰色
            mesh.materials.push_back(def);
            mesh.materialIndexMap["default"] = 0;
        }
    }
};
//光栅化，先阴影再光照
void rasterize(Vec3 sPts[3], Vec3 wPos[3], Vec3 norms[3], Vec2 uvs[3], Vec3 origW[3], const Material& mat, bool trans) {//光栅化函数
    float area = (sPts[1].x - sPts[0].x) * (sPts[2].y - sPts[0].y) - (sPts[1].y - sPts[0].y) * (sPts[2].x - sPts[0].x);//剔除面积为0（三点共线）的三角形
    if (abs(area) < 1.0f) return;
    //确定包围盒范围 加快计算速度
    int minX = max(0, (int)floor(min({ sPts[0].x, sPts[1].x, sPts[2].x })));
    int maxX = min(WIN_W - 1, (int)ceil(max({ sPts[0].x, sPts[1].x, sPts[2].x })));
    int minY = max(0, (int)floor(min({ sPts[0].y, sPts[1].y, sPts[2].y })));
    int maxY = min(WIN_H - 1, (int)ceil(max({ sPts[0].y, sPts[1].y, sPts[2].y })));

    for (int y = minY; y <= maxY; y++) {
        for (int x = minX; x <= maxX; x++) {
            float px = x + 0.5f, py = y + 0.5f;//通过插值计算三角形重心坐标
            float w0 = ((sPts[1].x - px) * (sPts[2].y - py) - (sPts[1].y - py) * (sPts[2].x - px)) / area;
            float w1 = ((sPts[2].x - px) * (sPts[0].y - py) - (sPts[2].y - py) * (sPts[0].x - px)) / area;
            float w2 = 1.0f - w0 - w1;
            if (w0 >= 0 && w1 >= 0 && w2 >= 0) {
                float oneOverW = sPts[0].z * w0 + sPts[1].z * w1 + sPts[2].z * w2;//插值计算
                int idx = y * WIN_W + x;//二维坐标映射成一维数组下标
                if (oneOverW > zBuffer[idx]) {//深度测试
                    if (!trans) zBuffer[idx] = oneOverW;
                    float w = 1.0f / oneOverW;//1/d 透视矫正
                    //插值计算
                    Vec3 N = (norms[0] * (sPts[0].z * w0) + norms[1] * (sPts[1].z * w1) + norms[2] * (sPts[2].z * w2)) * w;//法线
                    Vec3 P = (wPos[0] * (sPts[0].z * w0) + wPos[1] * (sPts[1].z * w1) + wPos[2] * (sPts[2].z * w2)) * w;//当前像素世界坐标
                    Vec3 oP = (origW[0] * (sPts[0].z * w0) + origW[1] * (sPts[1].z * w1) + origW[2] * (sPts[2].z * w2)) * w;//原始世界坐标
                    Vec2 uv = (uvs[0] * (sPts[0].z * w0) + uvs[1] * (sPts[1].z * w1) + uvs[2] * (sPts[2].z * w2)) * w;//纹理坐标
                    N = N.normalize();//重新归一化法线
                    Vec3 V = (viewPos - P).normalize();
                    Vec3 baseDiffuse = mat.sample(uv.u, uv.v);//获取纹理情况
                    //阴影遮挡计算（减少棱角感）
                    auto getShadow = [&](Vec3 wp, Vec3 lp, const vector<float>& b, Vec3 n) {
                        Vec3 sc = worldToShadowSpace(wp, lp, SHADOW_RES);
                        Vec3 L = (lp - wp).normalize();
                        float bias = max(0.05f * tan(acos(max(0.0f, n.dot(L)))), 0.02f);
                        int sx = (int)sc.x, sy = (int)sc.y;
                        if (sx < 0 || sx >= SHADOW_RES || sy < 0 || sy >= SHADOW_RES)
                            return 1.0f;
                        return (sc.z > b[sy * SHADOW_RES + sx] + bias) ? 0.2f : 1.0f;
                        };



                    float s1 = getShadow(oP, lightPos1, shadowBuffer1, N);
                    float s2 = getShadow(oP, lightPos2, shadowBuffer2, N);
                    float s3 = getShadow(oP, lightPos3, shadowBuffer3, N);
                    // 1. 调高全局环境光系数（在 main 函数上方或此处修改）
                    float ambientFactor = 0.4f; // 从 0.15f 调高到 0.4f

                    // 2. 修改光照计算 Lambda
                    auto calc = [&](Vec3 lP, Vec3 lC, float s) {
                        Vec3 L = (lP - P).normalize();

                        // 【核心修正】在相机空间，视点就在原点，视线向量是 P 指向 0
                        Vec3 V_cam = (Vec3(0, 0, 0) - P).normalize();
                        Vec3 H = (L + V_cam).normalize();

                        // --- 漫反射部分 ---
                        Vec3 mixcolor = (texture_weight > 0.0f) ? baseDiffuse : mat.diffuse;
                        // 增加一个光照增益因子 1.2f，让受光面更亮
                        Vec3 d = mixcolor.mult(lC) * max(N.dot(L), 0.0f) * s * 1.2f;

                        // --- 高光部分 ---
                        float nDotH = max(N.dot(H), 0.0f);

                        // 【修正】限制 Shininess 范围
                        // 你的 MTL 文件里 Ns=1000 太大了，会导致高光点缩成一个像素。建议限制在 128 以内
                        float specPower = mat.shininess;
                        if (specPower > 128.0f) specPower = 128.0f;
                        if (specPower < 10.0f)  specPower = 32.0f; // 防止太小导致全屏泛光

                        float specIntensity = pow(nDotH, specPower);

                        // 【修正】增强高光表现
                        // 即使 mat.specular 较暗，我们也强制叠加一个亮度系数（如 1.5f）
                        Vec3 sp = mat.specular.mult(lC) * specIntensity * s * 1.5f;

                        return d + sp;
                        };
                    Vec3 amb = mat.ambient.mult(baseDiffuse) * ambientFactor;//环境光项
                    s1 = light1On ? getShadow(oP, lightPos1, shadowBuffer1, N) : 0.0f;
                    Vec3 lightContribution1 = light1On ? calc(lightPos1, lightColor1, s1) : Vec3(0, 0, 0);
                    Vec3 res = amb + (calc(lightPos1, lightColor1, s1) + calc(lightPos2, lightColor2, s2) + calc(lightPos3, lightColor3, s3)) * globalLightIntensity;
                    Vec3 finalC(min(1.0f, res.x), min(1.0f, res.y), min(1.0f, res.z));//颜色截断
                    if (trans)
                        colorBuffer[idx] = colorBuffer[idx] * 0.4f + finalC * 0.6f;//半透明
                    else colorBuffer[idx] = finalC;
                }
            }
        }
    }
}
//shadowmapping
void renderShadowMap(vector<float>& buffer, Vec3 lPos, Mesh& mA, Mesh& mB, Mesh& mC) {
    fill(buffer.begin(), buffer.end(), 1e10f);//初始化为无穷远
    auto drawToShadow = [&](Mesh& m, Vec3 off, float scale) {
        for (auto& g : m.materialGroups) {
            for (int i = 0; i < g.indexCount; i += 3) {
                Vec3 pts[3];
                for (int j = 0; j < 3; j++)
                    pts[j] = worldToShadowSpace((m.vertices[m.indices[g.startIndex + i + j]].pos * scale) + off, lPos, SHADOW_RES);//世界坐标-》光源坐标
                float area = (pts[1].x - pts[0].x) * (pts[2].y - pts[0].y) - (pts[1].y - pts[0].y) * (pts[2].x - pts[0].x);//叉乘，2倍有向三角形面积
                if (abs(area) < 0.1f) continue;
                int minX = max(0, (int)min({ pts[0].x, pts[1].x, pts[2].x }));
                int maxX = min(SHADOW_RES - 1, (int)max({ pts[0].x, pts[1].x, pts[2].x }));//不能超过边界，取模型和屏幕边界的较小值
                int minY = max(0, (int)min({ pts[0].y, pts[1].y, pts[2].y }));
                int maxY = min(SHADOW_RES - 1, (int)max({ pts[0].y, pts[1].y, pts[2].y }));
                for (int y = minY; y <= maxY; y++)
                    for (int x = minX; x <= maxX; x++) {
                        float w0 = ((pts[1].x - x) * (pts[2].y - y) - (pts[1].y - y) * (pts[2].x - x)) / area;
                        float w1 = ((pts[2].x - x) * (pts[0].y - y) - (pts[2].y - y) * (pts[0].x - x)) / area;
                        float w2 = 1 - w0 - w1;
                        if (w0 >= 0 && w1 >= 0 && w2 >= 0) {//同号，点在三角形内部
                            float d = pts[0].z * w0 + pts[1].z * w1 + pts[2].z * w2;//线性插值
                            if (d < buffer[y * SHADOW_RES + x])
                                buffer[y * SHADOW_RES + x] = d;
                        }
                    }
            }
        }
        };
    drawToShadow(mA, Vec3(0, 0, 0), 1.0f);
    drawToShadow(mB, meshB_offset, 1.0f);
    drawToShadow(mC, meshPlain_offset, 20.0f);
}
//绘制与移动
void display() {
    renderShadowMap(shadowBuffer1, lightPos1, meshA, meshB, meshPlain);
    renderShadowMap(shadowBuffer2, lightPos2, meshA, meshB, meshPlain);
    renderShadowMap(shadowBuffer3, lightPos3, meshA, meshB, meshPlain);
    fill(zBuffer.begin(), zBuffer.end(), 0.0f);//清空深度缓冲

    Vec3 colorTop(0.035f, 0.114f, 0.255f), colorBottom(0.925f, 0.424f, 0.173f);//渐变背景色（ai）
    for (int y = 0; y < WIN_H; y++) {
        Vec3 row = colorTop * (1.0f - (float)y / WIN_H) + colorBottom * ((float)y / WIN_H);
        for (int x = 0; x < WIN_W; x++) colorBuffer[y * WIN_W + x] = row;
    }

    auto renderMesh = [&](Mesh& mesh, Vec3 offset, float scale, bool trans) {
        float cfY = cos(camYaw), sfY = sin(camYaw), cfP = cos(camPitch), sfP = sin(camPitch);

        // 物体自转的三角函数
        float cosO = cos(objRotY), sinO = sin(objRotY);
        for (auto& g : mesh.materialGroups) {

            const Material& m = mesh.materials[mesh.materialIndexMap.count(g.materialName) ? mesh.materialIndexMap[g.materialName] : 0];
            for (int i = 0; i < g.indexCount; i += 3) {
                Vec3 sPts[3], wPos[3], nRots[3], oW[3];
                Vec2 uvs[3]; bool clip = false;
                for (int j = 0; j < 3; j++) {
                    Vertex& v = mesh.vertices[mesh.indices[g.startIndex + i + j]];
                    // --- 第一步：物体本地旋转 (Model Matrix) ---
                // 假设绕物体自身的 Y 轴旋转
                    float localX = v.pos.x * cosO + v.pos.z * sinO;
                    float localZ = -v.pos.x * sinO + v.pos.z * cosO;
                    Vec3 localPos(localX, v.pos.y, localZ);
                    //世界变换
                    Vec3 wp = (localPos * scale) + offset;
                    oW[j] = wp;
                    uvs[j] = v.uv;
                    Vec3 pV, nR;
                    //相机变换
                    Vec3 rel = wp - camPos;
                    //绕y轴旋转
                    float x1 = cfY * rel.x + sfY * rel.z;
                    float z1 = -sfY * rel.x + cfY * rel.z;
                    //绕x轴旋转
                    pV = Vec3(x1, cfP * rel.y - sfP * z1, sfP * rel.y + cfP * z1);
                    //法向量也旋转
                    float nx1 = cfY * v.normal.x + sfY * v.normal.z, nz1 = -sfY * v.normal.x + cfY * v.normal.z;
                    nR = Vec3(nx1, cfP * v.normal.y - sfP * nz1, sfP * v.normal.y + cfP * nz1);

                    if (pV.z >= -0.000000001f) { //防止物体在相机后物体被裁剪，当距离极小时，将相机包围盒固定
                        pV.z = -0.1001f;
                    }

                    float f = 60.0f * PI / 180.0f;//视野角60度
                    float asp = (float)WIN_W / WIN_H;//宽高比和屏幕一致
                    float tH = tan(f / 2.0f);//透视，进大远小
                    //透视，3d转2d
                    sPts[j] = Vec3((pV.x / (tH * asp * (-pV.z)) + 1) * WIN_W * 0.5f,//除以 z → 实现「近大远小」 //除以 tan(f / 2)把视野角映射到屏幕范围//除以 aspect防止屏幕把世界拉变形
                        (pV.y / (tH * (-pV.z)) + 1) * WIN_H * 0.5f,
                        1.0f / (-pV.z));
                    wPos[j] = pV; nRots[j] = nR.normalize();//法线归一化
                }
                if (!clip) {
                    rasterize(sPts, wPos, nRots, uvs, oW, m, trans);
                }
            }
        }
        };
    //开始渲染建模
    renderMesh(meshA, Vec3(0, 0, 0), 1.0f, false);
    renderMesh(meshPlain, meshPlain_offset, 1.0f, false);
    renderMesh(meshB, meshB_offset, 1.0f, true);

    glBegin(GL_POINTS);
    for (int y = 0; y < WIN_H; y++) {
        for (int x = 0; x < WIN_W; x++) {
            if (1) {
                int idx = y * WIN_W + x;
                const Vec3& color = colorBuffer[idx];
                glColor3f(color.x, color.y, color.z);
                float screenX = (x + 0.5f) / WIN_W * 2.0f - 1.0f;
                float screenY = (y + 0.5f) / WIN_H * 2.0f - 1.0f;
                glVertex2f(screenX, screenY);
            }
        }
    }
    glEnd();
    glutSwapBuffers();
}

//窗口初始化
void reshape(int w, int h) {
    WIN_W = w; WIN_H = h;
    glViewport(0, 0, w, h);
    zBuffer.assign(w * h, 0);
    colorBuffer.assign(w * h, BG_COLOR);
}
//交互
void keyboard(unsigned char k, int x, int y) {
    float s = 1.0f;          //移动速度
    float rotStep = 0.1f;   //旋转灵敏度（弧度）
    float lightStep = 5.0f;

    //灯光控制(保持不变)
    if (k == 'i') lightPos1.y += lightStep;
    if (k == 'k') lightPos1.y -= lightStep;
    if (k == 'j') lightPos1.x -= lightStep;
    if (k == 'l') lightPos1.x += lightStep;
    if (k == 'u') lightPos1.z -= lightStep;
    if (k == 'o') lightPos1.z += lightStep;
    //切换模式
    if (k == 't') light1On = !light1On; //按 t 键切换 light1
    if (k == 'b') {
        if (texture_weight == 0.0f) {
            texture_weight = 0.7f;
        }
        else if (texture_weight == 0.7f) {
            texture_weight = 0.0f;
        }
    }
    if (cameraMode == FPS) {
        //自转
        if (k == 'r')objRotY += rotStep;
        if (k == 'f')objRotY -= rotStep;
        //旋转
        if (k == 'q') camYaw -= rotStep;
        if (k == 'e') camYaw += rotStep;


        //限制仰角范围
        if (camPitch > 1.5f) camPitch = 1.5f;
        if (camPitch < -1.5f) camPitch = -1.5f;

        //移动控制(WASD)
        Vec3 fwd(sin(camYaw), 0, -cos(camYaw)), rit(cos(camYaw), 0, sin(camYaw));
        if (k == 'w') camPos = camPos + fwd * s;
        if (k == 's') camPos = camPos - fwd * s;
        if (k == 'a') camPos = camPos - rit * s;
        if (k == 'd') camPos = camPos + rit * s;
    }
    else {
        if (k == '=') cameraZ += 1;
        if (k == '-') cameraZ -= 1;
    }

    glutPostRedisplay();
}

//调用
int main(int argc, char** argv) {
    Loader::loadMTL("D:/大作业final/地中海.mtl", meshA);
    Loader::loadOBJ("D:/大作业final/地中海.obj", meshA);
    Loader::loadMTL("D:/大作业final/transparent.mtl", meshB);
    Loader::loadOBJ("D:/大作业final/transparent.obj", meshB);
    Loader::loadMTL("D:/大作业final/ground.mtl", meshPlain);
    Loader::loadOBJ("D:/大作业final/ground.obj", meshPlain);

    if (!meshPlain.materials.empty()) {//设置贴图并添加平倍数
        const char* pngPath = "D:/大作业final/final1.jpg";
        meshPlain.materials[0].textureData = stbi_load(pngPath, &meshPlain.materials[0].texW, &meshPlain.materials[0].texH, &meshPlain.materials[0].texCh, 0);
        for (auto& v : meshPlain.vertices) {
            v.uv.u *= 10.0f;
            v.uv.v *= 10.0f;
        }
    }
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB);
    glutInitWindowSize(400, 300);
    glutCreateWindow("地中海");
    //初始化缓冲区
    zBuffer.assign(800 * 600, 0);
    colorBuffer.assign(800 * 600, BG_COLOR);
    shadowBuffer1.assign(SHADOW_RES * SHADOW_RES, 1e10f);
    shadowBuffer2.assign(SHADOW_RES * SHADOW_RES, 1e10f);
    shadowBuffer3.assign(SHADOW_RES * SHADOW_RES, 1e10f);

    glutReshapeFunc(reshape);
    glutDisplayFunc(display);
    glutKeyboardFunc(keyboard);
    glutMainLoop();
    return 0;
}
