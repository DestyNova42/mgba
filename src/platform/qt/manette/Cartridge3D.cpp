/* mGBA - mode manette (fork DestyNova42/mgba)
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#include "Cartridge3D.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <cstring>
#include <vector>

#include <cstdio>
#include <cstdlib>
#include <QDebug>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMatrix3x3>
#include <QMatrix4x4>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <QOpenGLFramebufferObject>
#include <QOpenGLShaderProgram>
#include <QOpenGLVertexArrayObject>
#include <QPainter>
#include <QPainterPath>
#include <QQuaternion>
#include <QVector2D>
#include <QVector3D>

namespace
{
const char* VERTEX = R"(
attribute vec3 a_pos;
attribute vec3 a_normal;
attribute vec2 a_uv;
uniform mat4 u_mvp;
uniform mat4 u_model;
uniform mat3 u_normal;
varying vec3 v_normal;
varying vec3 v_pos;
varying vec2 v_uv;
void main() {
  vec4 p = u_model * vec4(a_pos, 1.0);
  v_pos = p.xyz;
  v_normal = u_normal * a_normal;
  v_uv = a_uv;
  gl_Position = u_mvp * vec4(a_pos, 1.0);
}
)";

const char* FRAGMENT = R"(
#ifdef GL_ES
precision mediump float;
#endif
uniform sampler2D u_tex;
uniform float u_has_tex;
uniform vec4 u_color;
uniform float u_shine;
uniform float u_spec;
uniform vec3 u_eye;
varying vec3 v_normal;
varying vec3 v_pos;
varying vec2 v_uv;
void main() {
  vec4 base = u_color;
  if (u_has_tex > 0.5)
    base *= texture2D(u_tex, v_uv);
  vec3 n = normalize(v_normal);
  vec3 v = normalize(u_eye - v_pos);
  if (dot(n, v) < 0.0)
    n = -n;
  vec3 key = normalize(vec3(-0.45, 0.65, 0.9));
  vec3 fill = normalize(vec3(0.7, -0.2, 0.6));
  vec3 rim = normalize(vec3(0.2, 0.9, -0.8));
  float diff = max(dot(n, key), 0.0) * 0.85 + max(dot(n, fill), 0.0) * 0.28 + 0.26;
  vec3 h = normalize(key + v);
  float spec = pow(max(dot(n, h), 0.0), u_shine) * u_spec;
  float r = pow(1.0 - max(dot(n, v), 0.0), 3.0) * 0.35 + max(dot(n, rim), 0.0) * 0.12;
  vec3 color = base.rgb * diff + vec3(spec + r * 0.6);
  gl_FragColor = vec4(color, 1.0);
}
)";

struct Primitive
{
  std::vector<float> data;  // x y z nx ny nz u v
  std::vector<quint32> indices;
  int material = -1;
  unsigned vbo = 0, ibo = 0;
};

struct Material
{
  QImage image;
  QVector4D color{1, 1, 1, 1};
  float shine = 24, spec = 0.25f;
  unsigned tex = 0;
};

QMatrix4x4 NodeMatrix(const QJsonObject& node)
{
  QMatrix4x4 m;
  if (node.contains(QStringLiteral("matrix")))
  {
    const QJsonArray a = node[QStringLiteral("matrix")].toArray();
    float v[16];
    for (int i = 0; i < 16; ++i)
      v[i] = static_cast<float>(a[i].toDouble());
    // glTF is column-major, QMatrix4x4(const float*) reads row-major
    m = QMatrix4x4(v).transposed();
    return m;
  }
  if (node.contains(QStringLiteral("translation")))
  {
    const QJsonArray t = node[QStringLiteral("translation")].toArray();
    m.translate(float(t[0].toDouble()), float(t[1].toDouble()), float(t[2].toDouble()));
  }
  if (node.contains(QStringLiteral("rotation")))
  {
    const QJsonArray r = node[QStringLiteral("rotation")].toArray();
    m.rotate(QQuaternion(float(r[3].toDouble()), float(r[0].toDouble()), float(r[1].toDouble()),
                         float(r[2].toDouble())));
  }
  if (node.contains(QStringLiteral("scale")))
  {
    const QJsonArray s = node[QStringLiteral("scale")].toArray();
    m.scale(float(s[0].toDouble()), float(s[1].toDouble()), float(s[2].toDouble()));
  }
  return m;
}
}  // namespace

struct Cartridge3D::Impl
{
  bool tried = false;
  bool ok = false;
  QJsonObject json;
  QByteArray bin;
  std::vector<Primitive> prims;
  std::vector<Material> mats;
  int label_material = -1;
  QRectF label_uv;  // part of the label texture covered by the label
  QImage label_base;
  QString label_key;
  bool label_dirty = false;
  QMatrix4x4 orient;  // world -> facing the camera, centred, unit size

  std::unique_ptr<QOpenGLContext> ctx;
  std::unique_ptr<QOffscreenSurface> surface;
  std::unique_ptr<QOpenGLFramebufferObject> fbo, resolve;
  std::unique_ptr<QOpenGLShaderProgram> program;
  std::unique_ptr<QOpenGLVertexArrayObject> vao;

  const char* Accessor(int index, int& count, int& stride, int& comps, int& type)
  {
    const QJsonObject acc = json[QStringLiteral("accessors")].toArray()[index].toObject();
    const QJsonObject view =
        json[QStringLiteral("bufferViews")].toArray()[acc[QStringLiteral("bufferView")].toInt()].toObject();
    count = acc[QStringLiteral("count")].toInt();
    type = acc[QStringLiteral("componentType")].toInt();
    const QString t = acc[QStringLiteral("type")].toString();
    comps = t == QStringLiteral("SCALAR") ? 1 :
            t == QStringLiteral("VEC2")   ? 2 :
            t == QStringLiteral("VEC3")   ? 3 :
            t == QStringLiteral("VEC4")   ? 4 :
                                            16;
    const int size = type == 5126 || type == 5125 ? 4 : type == 5123 || type == 5122 ? 2 : 1;
    stride = view[QStringLiteral("byteStride")].toInt(comps * size);
    const qsizetype offset =
        view[QStringLiteral("byteOffset")].toInt() + acc[QStringLiteral("byteOffset")].toInt();
    if (offset + qsizetype(stride) * (count - 1) + comps * size > bin.size())
      return nullptr;
    return bin.constData() + offset;
  }

  bool Load()
  {
    QFile f(QStringLiteral(":/Manette/Models/gba_cartridge.glb"));
    if (!f.open(QIODevice::ReadOnly))
      return false;
    const QByteArray glb = f.readAll();
    if (glb.size() < 28 || std::memcmp(glb.constData(), "glTF", 4) != 0)
      return false;
    quint32 json_len, bin_len;
    std::memcpy(&json_len, glb.constData() + 12, 4);
    json = QJsonDocument::fromJson(glb.mid(20, json_len)).object();
    const qsizetype b0 = 20 + json_len;
    std::memcpy(&bin_len, glb.constData() + b0, 4);
    bin = glb.mid(b0 + 8, bin_len);

    // materials and their pictures
    const QJsonArray images = json[QStringLiteral("images")].toArray();
    const QJsonArray textures = json[QStringLiteral("textures")].toArray();
    const QJsonArray views = json[QStringLiteral("bufferViews")].toArray();
    for (const QJsonValue& mv : json[QStringLiteral("materials")].toArray())
    {
      const QJsonObject m = mv.toObject();
      Material mat;
      const QJsonObject pbr = m[QStringLiteral("pbrMetallicRoughness")].toObject();
      if (pbr.contains(QStringLiteral("baseColorFactor")))
      {
        const QJsonArray c = pbr[QStringLiteral("baseColorFactor")].toArray();
        mat.color = QVector4D(float(c[0].toDouble()), float(c[1].toDouble()), float(c[2].toDouble()),
                              float(c[3].toDouble()));
      }
      if (pbr.contains(QStringLiteral("baseColorTexture")))
      {
        const int ti = pbr[QStringLiteral("baseColorTexture")].toObject()[QStringLiteral("index")].toInt();
        const int ii = textures[ti].toObject()[QStringLiteral("source")].toInt();
        const QJsonObject view = views[images[ii].toObject()[QStringLiteral("bufferView")].toInt()].toObject();
        mat.image = QImage::fromData(bin.mid(view[QStringLiteral("byteOffset")].toInt(),
                                             view[QStringLiteral("byteLength")].toInt()));
      }
      const QString name = m[QStringLiteral("name")].toString().toLower();
      if (name.contains(QStringLiteral("label")))
      {
        label_material = int(mats.size());
        mat.shine = 40;
        mat.spec = 0.18f;
      }
      else if (name.contains(QStringLiteral("screw")))
      {
        mat.shine = 60;
        mat.spec = 0.6f;
      }
      else if (name.contains(QStringLiteral("smooth")))
      {
        mat.shine = 48;
        mat.spec = 0.32f;
        mat.color *= QVector4D(1.55f, 1.55f, 1.6f, 1);  // the grey of the real cartridges
      }
      else if (name.contains(QStringLiteral("rough")))
      {
        mat.shine = 18;
        mat.spec = 0.12f;
        mat.color *= QVector4D(1.55f, 1.55f, 1.6f, 1);
      }
      else
      {
        mat.shine = 18;
        mat.spec = 0.12f;
      }
      mats.push_back(std::move(mat));
    }

    // meshes, in world space
    const QJsonArray nodes = json[QStringLiteral("nodes")].toArray();
    const QJsonArray meshes = json[QStringLiteral("meshes")].toArray();
    std::function<void(int, const QMatrix4x4&)> walk = [&](int index, const QMatrix4x4& parent) {
      const QJsonObject node = nodes[index].toObject();
      const QMatrix4x4 world = parent * NodeMatrix(node);
      if (node.contains(QStringLiteral("mesh")))
      {
        const QMatrix3x3 normal_m = world.normalMatrix();
        for (const QJsonValue& pv :
             meshes[node[QStringLiteral("mesh")].toInt()].toObject()[QStringLiteral("primitives")].toArray())
        {
          const QJsonObject p = pv.toObject();
          const QJsonObject attr = p[QStringLiteral("attributes")].toObject();
          int count, stride, comps, type;
          const char* pos = Accessor(attr[QStringLiteral("POSITION")].toInt(), count, stride, comps, type);
          if (!pos || type != 5126)
            continue;
          int nc = 0, ns = 0, ncomp = 0, ntype = 0, uc = 0, us = 0, ucomp = 0, utype = 0;
          const char* nor = attr.contains(QStringLiteral("NORMAL")) ?
                                Accessor(attr[QStringLiteral("NORMAL")].toInt(), nc, ns, ncomp, ntype) :
                                nullptr;
          const char* uv = attr.contains(QStringLiteral("TEXCOORD_0")) ?
                               Accessor(attr[QStringLiteral("TEXCOORD_0")].toInt(), uc, us, ucomp, utype) :
                               nullptr;
          Primitive prim;
          prim.material = p[QStringLiteral("material")].toInt(-1);
          prim.data.reserve(size_t(count) * 8);
          for (int i = 0; i < count; ++i)
          {
            float v[3] = {0, 0, 0}, n[3] = {0, 0, 1}, t[2] = {0, 0};
            std::memcpy(v, pos + qsizetype(i) * stride, 12);
            if (nor && nc == count)
              std::memcpy(n, nor + qsizetype(i) * ns, 12);
            if (uv && uc == count && utype == 5126)
              std::memcpy(t, uv + qsizetype(i) * us, 8);
            const QVector3D wp = world.map(QVector3D(v[0], v[1], v[2]));
            const float* nm = normal_m.constData();  // column-major
            QVector3D wn(nm[0] * n[0] + nm[3] * n[1] + nm[6] * n[2],
                         nm[1] * n[0] + nm[4] * n[1] + nm[7] * n[2],
                         nm[2] * n[0] + nm[5] * n[1] + nm[8] * n[2]);
            wn.normalize();
            prim.data.insert(prim.data.end(), {wp.x(), wp.y(), wp.z(), wn.x(), wn.y(), wn.z(), t[0], t[1]});
          }
          if (p.contains(QStringLiteral("indices")))
          {
            int ic, is, icomp, itype;
            const char* idx = Accessor(p[QStringLiteral("indices")].toInt(), ic, is, icomp, itype);
            if (!idx)
              continue;
            prim.indices.resize(ic);
            for (int i = 0; i < ic; ++i)
            {
              const char* at = idx + qsizetype(i) * is;
              if (itype == 5125)
                std::memcpy(&prim.indices[i], at, 4);
              else if (itype == 5123)
              {
                quint16 x;
                std::memcpy(&x, at, 2);
                prim.indices[i] = x;
              }
              else
                prim.indices[i] = quint8(*at);
            }
          }
          else
          {
            for (int i = 0; i < count; ++i)
              prim.indices.push_back(quint32(i));
          }
          prims.push_back(std::move(prim));
        }
      }
      for (const QJsonValue& c : node[QStringLiteral("children")].toArray())
        walk(c.toInt(), world);
    };
    for (const QJsonValue& scene : json[QStringLiteral("scenes")].toArray())
    {
      for (const QJsonValue& n : scene.toObject()[QStringLiteral("nodes")].toArray())
        walk(n.toInt(), QMatrix4x4());
      break;
    }
    if (prims.empty())
      return false;

    // Orientation from the label: its normal faces the camera, the top of its picture up.
    QVector3D lo(1e9f, 1e9f, 1e9f), hi(-1e9f, -1e9f, -1e9f);
    for (const Primitive& p : prims)
    {
      for (size_t i = 0; i < p.data.size(); i += 8)
      {
        const QVector3D v(p.data[i], p.data[i + 1], p.data[i + 2]);
        lo = QVector3D(std::min(lo.x(), v.x()), std::min(lo.y(), v.y()), std::min(lo.z(), v.z()));
        hi = QVector3D(std::max(hi.x(), v.x()), std::max(hi.y(), v.y()), std::max(hi.z(), v.z()));
      }
    }
    QVector3D front(0, 0, 1), up(0, 1, 0);
    for (const Primitive& p : prims)
    {
      if (p.material != label_material || label_material < 0)
        continue;
      QVector3D n_sum, centre;
      float umin = 1, umax = 0, vmin = 1, vmax = 0;
      const size_t count = p.data.size() / 8;
      for (size_t i = 0; i < count; ++i)
      {
        const float* d = &p.data[i * 8];
        n_sum += QVector3D(d[3], d[4], d[5]);
        centre += QVector3D(d[0], d[1], d[2]);
        umin = std::min(umin, d[6]);
        umax = std::max(umax, d[6]);
        vmin = std::min(vmin, d[7]);
        vmax = std::max(vmax, d[7]);
      }
      centre /= float(count);
      label_uv = QRectF(umin, vmin, umax - umin, vmax - vmin);
      front = n_sum.normalized();
      // label normal: pointing away from the body
      const QVector3D body_centre = (lo + hi) / 2;
      if (QVector3D::dotProduct(front, centre - body_centre) < 0)
        front = -front;
      // gradient of v on the label plane (least squares)
      QVector3D e1 = QVector3D::crossProduct(front, QVector3D(0, 1, 0));
      if (e1.length() < 0.1f)
        e1 = QVector3D::crossProduct(front, QVector3D(1, 0, 0));
      e1.normalize();
      const QVector3D e2 = QVector3D::crossProduct(front, e1).normalized();
      double sxx = 0, sxy = 0, syy = 0, sxv = 0, syv = 0;
      float vmean = 0;
      for (size_t i = 0; i < count; ++i)
        vmean += p.data[i * 8 + 7];
      vmean /= float(count);
      for (size_t i = 0; i < count; ++i)
      {
        const float* d = &p.data[i * 8];
        const QVector3D q = QVector3D(d[0], d[1], d[2]) - centre;
        const double x = QVector3D::dotProduct(q, e1), y = QVector3D::dotProduct(q, e2);
        const double v = d[7] - vmean;
        sxx += x * x;
        sxy += x * y;
        syy += y * y;
        sxv += x * v;
        syv += y * v;
      }
      const double det = sxx * syy - sxy * sxy;
      if (std::abs(det) > 1e-12)
      {
        const double gx = (syy * sxv - sxy * syv) / det;
        const double gy = (sxx * syv - sxy * sxv) / det;
        // The label picture is stored upside down: its top is where v grows.
        up = (e1 * float(gx) + e2 * float(gy)).normalized();
      }
    }
    up = (up - front * QVector3D::dotProduct(up, front)).normalized();
    const QVector3D right = QVector3D::crossProduct(up, front).normalized();
    QMatrix4x4 rot(right.x(), right.y(), right.z(), 0, up.x(), up.y(), up.z(), 0, front.x(), front.y(),
                   front.z(), 0, 0, 0, 0, 1);
    // centre and size
    const QVector3D c = (lo + hi) / 2;
    float extent = 0;
    for (const Primitive& p : prims)
    {
      for (size_t i = 0; i < p.data.size(); i += 8)
      {
        const QVector3D v = rot.map(QVector3D(p.data[i], p.data[i + 1], p.data[i + 2]) - c);
        extent = std::max({extent, std::abs(v.x()), std::abs(v.y())});
      }
    }
    orient.setToIdentity();
    orient.scale(1.0f / std::max(extent, 1e-6f));
    orient *= rot;
    orient.translate(-c);

    if (label_material >= 0)
      label_base = mats[label_material].image;
    return true;
  }

  bool InitGL()
  {
    ctx = std::make_unique<QOpenGLContext>();
    if (QOpenGLContext* shared = QOpenGLContext::globalShareContext())
      ctx->setFormat(shared->format());
    if (!ctx->create())
    {
      fprintf(stderr, "Mode manette : contexte OpenGL impossible\n");
      return false;
    }
    surface = std::make_unique<QOffscreenSurface>();
    surface->setFormat(ctx->format());
    surface->create();
    if (!ctx->makeCurrent(surface.get()))
    {
      fprintf(stderr, "Mode manette : surface OpenGL impossible\n");
      return false;
    }
    program = std::make_unique<QOpenGLShaderProgram>();
    if (!program->addShaderFromSourceCode(QOpenGLShader::Vertex, VERTEX) ||
        !program->addShaderFromSourceCode(QOpenGLShader::Fragment, FRAGMENT))
    {
      fprintf(stderr, "Mode manette : shaders : %s\n", qPrintable(program->log()));
      return false;
    }
    program->bindAttributeLocation("a_pos", 0);
    program->bindAttributeLocation("a_normal", 1);
    program->bindAttributeLocation("a_uv", 2);
    if (!program->link())
    {
      fprintf(stderr, "Mode manette : shaders : %s\n", qPrintable(program->log()));
      return false;
    }
    vao = std::make_unique<QOpenGLVertexArrayObject>();
    vao->create();  // needed by core profiles, harmless elsewhere
    QOpenGLFunctions* gl = ctx->functions();
    for (Primitive& p : prims)
    {
      gl->glGenBuffers(1, &p.vbo);
      gl->glBindBuffer(GL_ARRAY_BUFFER, p.vbo);
      gl->glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(p.data.size() * sizeof(float)), p.data.data(),
                       GL_STATIC_DRAW);
      gl->glGenBuffers(1, &p.ibo);
      gl->glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, p.ibo);
      gl->glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(p.indices.size() * sizeof(quint32)),
                       p.indices.data(), GL_STATIC_DRAW);
    }
    for (Material& m : mats)
      Upload(m);
    return true;
  }

  void Upload(Material& m)
  {
    if (m.image.isNull())
      return;
    QOpenGLFunctions* gl = ctx->functions();
    if (!m.tex)
      gl->glGenTextures(1, &m.tex);
    QImage img = m.image.convertToFormat(QImage::Format_RGBA8888);
    gl->glBindTexture(GL_TEXTURE_2D, m.tex);
    gl->glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, img.width(), img.height(), 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, img.constBits());
    gl->glGenerateMipmap(GL_TEXTURE_2D);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  }
};

Cartridge3D::Cartridge3D() : d(std::make_unique<Impl>()) {}

Cartridge3D::~Cartridge3D()
{
  if (d->ctx && d->surface && d->ctx->makeCurrent(d->surface.get()))
  {
    QOpenGLFunctions* gl = d->ctx->functions();
    for (Primitive& p : d->prims)
    {
      gl->glDeleteBuffers(1, &p.vbo);
      gl->glDeleteBuffers(1, &p.ibo);
    }
    for (Material& m : d->mats)
    {
      if (m.tex)
        gl->glDeleteTextures(1, &m.tex);
    }
    d->fbo.reset();
    d->resolve.reset();
    d->program.reset();
    d->vao.reset();
    d->ctx->doneCurrent();
  }
}

bool Cartridge3D::Available()
{
  if (!d->tried)
  {
    d->tried = true;
    const bool loaded = d->Load();
    d->ok = loaded && d->InitGL();
    if (!d->ok)
      fprintf(stderr, "Mode manette : cartouche 3D indisponible (%s)\n", loaded ? "OpenGL" : "modèle");
  }
  return d->ok;
}

QString Cartridge3D::LabelKey() const
{
  return d->label_key;
}

void Cartridge3D::SetLabel(const QImage& label, const QString& key)
{
  if (key == d->label_key || d->label_material < 0 || d->label_base.isNull())
    return;
  d->label_key = key;
  QImage tex = d->label_base.convertToFormat(QImage::Format_RGB32);
  if (!label.isNull())
  {
    const QRectF uv = d->label_uv;
    const QRectF target(uv.x() * tex.width(), uv.y() * tex.height(), uv.width() * tex.width(),
                        uv.height() * tex.height());
    QPainter p(&tex);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.setRenderHint(QPainter::Antialiasing);
    // stored upside down in the texture (seen through the model's mapping)
    p.translate(target.center());
    p.scale(1, -1);
    const QRectF local(-target.width() / 2, -target.height() / 2, target.width(), target.height());
    QPainterPath clip;
    const qreal radius = target.height() * 0.06;
    clip.addRoundedRect(local.adjusted(1, 1, -1, -1), radius, radius);
    p.fillRect(local.adjusted(-2, -2, 2, 2), QColor(236, 236, 236));
    p.setClipPath(clip);
    p.drawImage(local, label);
  }
  d->mats[d->label_material].image = tex;
  d->label_dirty = true;
}

QImage Cartridge3D::Render(const QSize& size, float yaw, float pitch)
{
  if (!Available() || size.isEmpty())
    return {};
  if (!d->ctx->makeCurrent(d->surface.get()))
  {
    fprintf(stderr, "%s\n", "Mode manette : cartouche 3D, contexte OpenGL indisponible");
    return {};
  }
  QOpenGLFunctions* gl = d->ctx->functions();
  if (d->label_dirty)
  {
    d->label_dirty = false;
    d->Upload(d->mats[d->label_material]);
  }
  if (!d->fbo || d->fbo->size() != size)
  {
    QOpenGLFramebufferObjectFormat fmt;
    fmt.setAttachment(QOpenGLFramebufferObject::Depth);
    fmt.setSamples(4);
    d->fbo = std::make_unique<QOpenGLFramebufferObject>(size, fmt);
    d->resolve = std::make_unique<QOpenGLFramebufferObject>(size);
  }
  d->fbo->bind();
  gl->glViewport(0, 0, size.width(), size.height());
  gl->glClearColor(0, 0, 0, 0);
  gl->glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  gl->glEnable(GL_DEPTH_TEST);
  gl->glDisable(GL_CULL_FACE);

  QMatrix4x4 proj;
  const float aspect = float(size.width()) / float(size.height());
  proj.perspective(24.0f, aspect, 0.1f, 20.0f);
  QMatrix4x4 view;
  // the whole cartridge fits, whatever the shape of the picture
  const QVector3D eye(0, 0, std::max(3.3f, 1.22f / (0.2126f * aspect)));
  view.lookAt(eye, QVector3D(0, 0, 0), QVector3D(0, 1, 0));
  QMatrix4x4 model;
  model.rotate(pitch, 1, 0, 0);
  model.rotate(yaw, 0, 1, 0);
  model *= d->orient;

  QOpenGLVertexArrayObject::Binder vao_binder(d->vao.get());
  d->program->bind();
  d->program->setUniformValue("u_mvp", proj * view * model);
  d->program->setUniformValue("u_model", model);
  d->program->setUniformValue("u_normal", model.normalMatrix());
  d->program->setUniformValue("u_eye", eye);
  d->program->setUniformValue("u_tex", 0);
  gl->glActiveTexture(GL_TEXTURE0);
  for (const Primitive& p : d->prims)
  {
    const Material* m = p.material >= 0 && p.material < int(d->mats.size()) ? &d->mats[p.material] : nullptr;
    d->program->setUniformValue("u_color", m ? m->color : QVector4D(0.5f, 0.5f, 0.5f, 1));
    d->program->setUniformValue("u_has_tex", m && m->tex ? 1.0f : 0.0f);
    d->program->setUniformValue("u_shine", m ? m->shine : 20.0f);
    d->program->setUniformValue("u_spec", m ? m->spec : 0.2f);
    if (m && m->tex)
      gl->glBindTexture(GL_TEXTURE_2D, m->tex);
    gl->glBindBuffer(GL_ARRAY_BUFFER, p.vbo);
    gl->glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, p.ibo);
    for (int a = 0; a < 3; ++a)
      gl->glEnableVertexAttribArray(GLuint(a));
    gl->glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<void*>(0));
    gl->glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<void*>(12));
    gl->glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<void*>(24));
    gl->glDrawElements(GL_TRIANGLES, GLsizei(p.indices.size()), GL_UNSIGNED_INT, nullptr);
  }
  d->program->release();
  d->fbo->release();
  QOpenGLFramebufferObject::blitFramebuffer(d->resolve.get(), d->fbo.get());
  QImage out = d->resolve->toImage(true);
  d->ctx->doneCurrent();
  return out;
}
