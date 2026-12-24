#include "targets/cm85_rt_npu/rt_scene.h"

#include "targets/cm85_rt_npu/rt_npu_quant.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef RT_SCENE_HOST
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#endif

#define RT_SPHERE_COUNT 9u
#define RT_T_MIN 0.002f
#define RT_T_MAX 30.0f
#define RT_PI 3.14159265f
#define RT_FOV 0.60f
#define RT_SPIN 0.55f
#define RT_LIGHT_X 1.70f
#define RT_LIGHT_Y 4.40f
#define RT_LIGHT_Z 1.10f
#define RT_LIGHT_R 0.62f

typedef struct
{
    float x;
    float y;
    float z;
} vec3_t;

typedef struct
{
    vec3_t albedo;
    vec3_t emission;
    float metallic;
    float roughness;
    float spec_bias;
} rt_mat_t;

typedef struct
{
    vec3_t center;
    float radius;
    const rt_mat_t *mat;
} rt_sphere_t;

typedef struct
{
    float t;
    vec3_t pos;
    vec3_t normal;
    const rt_mat_t *mat;
    bool hit;
    bool local;
} rt_hit_t;

typedef struct
{
    vec3_t linear;
    vec3_t normal;
    float inv_depth;
} rt_sample_t;

typedef struct
{
    vec3_t pos;
    vec3_t fwd;
    vec3_t right;
    vec3_t up;
} rt_cam_t;

static const rt_mat_t g_mat_ice = {
    {0.70f, 0.80f, 0.94f}, {0.0f, 0.0f, 0.0f}, 0.0f, 0.02f, 0.62f,
};
static const rt_mat_t g_mat_leaf = {
    {0.03f, 0.46f, 0.08f}, {0.0f, 0.0f, 0.0f}, 0.0f, 0.85f, 0.04f,
};
static const rt_mat_t g_mat_trunk = {
    {0.32f, 0.14f, 0.05f}, {0.0f, 0.0f, 0.0f}, 0.0f, 0.80f, 0.0f,
};
static const rt_mat_t g_mat_red = {
    {0.95f, 0.02f, 0.015f}, {0.0f, 0.0f, 0.0f}, 1.0f, 0.035f, 0.0f,
};
static const rt_mat_t g_mat_gold = {
    {1.00f, 0.78f, 0.16f}, {0.0f, 0.0f, 0.0f}, 1.0f, 0.03f, 0.0f,
};
static const rt_mat_t g_mat_star = {
    {1.00f, 0.90f, 0.40f}, {1.35f, 0.82f, 0.22f}, 0.90f, 0.04f, 0.0f,
};

static rt_sphere_t g_spheres[RT_SPHERE_COUNT];
static bool g_geom_ready = false;
static float g_cos = 1.0f;
static float g_sin = 0.0f;

static inline vec3_t v3(float x, float y, float z)
{
    vec3_t v = {x, y, z};
    return v;
}

static inline vec3_t v3_add(vec3_t a, vec3_t b)
{
    return v3(a.x + b.x, a.y + b.y, a.z + b.z);
}

static inline vec3_t v3_sub(vec3_t a, vec3_t b)
{
    return v3(a.x - b.x, a.y - b.y, a.z - b.z);
}

static inline vec3_t v3_scale(vec3_t a, float s)
{
    return v3(a.x * s, a.y * s, a.z * s);
}

static inline vec3_t v3_mul(vec3_t a, vec3_t b)
{
    return v3(a.x * b.x, a.y * b.y, a.z * b.z);
}

static inline float v3_dot(vec3_t a, vec3_t b)
{
    return (a.x * b.x) + (a.y * b.y) + (a.z * b.z);
}

static inline vec3_t v3_cross(vec3_t a, vec3_t b)
{
    return v3((a.y * b.z) - (a.z * b.y), (a.z * b.x) - (a.x * b.z), (a.x * b.y) - (a.y * b.x));
}

static inline vec3_t v3_norm(vec3_t a)
{
    float len2 = v3_dot(a, a);
    float inv = (len2 > 1.0e-12f) ? (1.0f / sqrtf(len2)) : 0.0f;
    return v3_scale(a, inv);
}

static inline float clampf(float x, float lo, float hi)
{
    if (x < lo)
    {
        return lo;
    }
    if (x > hi)
    {
        return hi;
    }
    return x;
}

#ifdef RT_SCENE_HOST
static inline uint32_t rt_rng_next(uint32_t *state)
{
    uint32_t x = *state;

    x ^= x << 13u;
    x ^= x >> 17u;
    x ^= x << 5u;
    *state = x;
    return x;
}

static inline float rt_rand01(uint32_t *state)
{
    return (float)(rt_rng_next(state) & 0x00FFFFFFu) * (1.0f / 16777216.0f);
}
#endif

static vec3_t rt_to_local(vec3_t w)
{
    return v3((g_cos * w.x) + (g_sin * w.z), w.y, (-g_sin * w.x) + (g_cos * w.z));
}

static vec3_t rt_to_world(vec3_t l)
{
    return v3((g_cos * l.x) - (g_sin * l.z), l.y, (g_sin * l.x) + (g_cos * l.z));
}

static void rt_prepare_geometry(void)
{
    /* Local-space centers. Rotation is applied to the ray, not the primitives. */
    static const float k_spheres[RT_SPHERE_COUNT][4] = {
        {0.470f, 0.52f, 0.171f, 0.110f},  {-0.470f, 0.52f, -0.171f, 0.110f},
        {-0.059f, 0.98f, 0.335f, 0.100f}, {0.059f, 0.98f, -0.335f, 0.100f},
        {0.199f, 1.15f, 0.167f, 0.090f},  {-0.199f, 1.15f, -0.167f, 0.090f},
        {-0.173f, 1.40f, 0.100f, 0.085f}, {0.173f, 1.40f, -0.100f, 0.085f},
        {0.0f, 2.00f, 0.0f, 0.120f},
    };
    static const rt_mat_t *const k_mats[RT_SPHERE_COUNT] = {
        &g_mat_red,  &g_mat_gold, &g_mat_gold, &g_mat_red,  &g_mat_red,
        &g_mat_gold, &g_mat_gold, &g_mat_red,  &g_mat_star,
    };

    if (g_geom_ready)
    {
        return;
    }
    for (size_t i = 0u; i < RT_SPHERE_COUNT; i++)
    {
        g_spheres[i].center = v3(k_spheres[i][0], k_spheres[i][1], k_spheres[i][2]);
        g_spheres[i].radius = k_spheres[i][3];
        g_spheres[i].mat = k_mats[i];
    }
    g_geom_ready = true;
}

static void rt_set_spin(float time_s)
{
    float angle = time_s * RT_SPIN;

    g_cos = cosf(angle);
    g_sin = sinf(angle);
}

static void rt_commit(rt_hit_t *best, float t, vec3_t pos, vec3_t normal, const rt_mat_t *mat,
                      bool local)
{
    if ((t <= RT_T_MIN) || (t >= best->t))
    {
        return;
    }
    best->hit = true;
    best->t = t;
    best->pos = pos;
    best->normal = normal;
    best->mat = mat;
    best->local = local;
}

static bool rt_quad(float a, float b, float c, float *t0, float *t1)
{
    float disc = 0.0f;
    float s = 0.0f;

    if ((a > -1.0e-7f) && (a < 1.0e-7f))
    {
        if ((b > -1.0e-7f) && (b < 1.0e-7f))
        {
            return false;
        }
        *t0 = -c / b;
        *t1 = *t0;
        return true;
    }
    disc = (b * b) - (4.0f * a * c);
    if (disc < 0.0f)
    {
        return false;
    }
    s = sqrtf(disc);
    *t0 = (-b - s) / (2.0f * a);
    *t1 = (-b + s) / (2.0f * a);
    return true;
}

static vec3_t rt_sky(vec3_t dir)
{
    float t = clampf((dir.y * 1.45f) + 0.02f, 0.0f, 1.0f);
    vec3_t horizon = v3(0.55f, 0.74f, 0.98f);
    vec3_t zenith = v3(0.04f, 0.16f, 0.58f);
    vec3_t sun_dir = v3_norm(v3(RT_LIGHT_X, RT_LIGHT_Y, RT_LIGHT_Z));
    float sun = 0.0f;
    vec3_t sky = {0};

    t = t * t;
    sky = v3_add(v3_scale(horizon, 1.0f - t), v3_scale(zenith, t));
    sun = clampf(v3_dot(dir, sun_dir), 0.0f, 1.0f);
    sun = sun * sun;
    sun = sun * sun;
    return v3_add(sky, v3_scale(v3(0.70f, 0.38f, 0.08f), sun));
}

static void rt_disk(rt_hit_t *best, vec3_t ro, vec3_t rd, float y, float radius, vec3_t normal,
                    const rt_mat_t *mat, bool local)
{
    float t = 0.0f;
    vec3_t p = {0};
    float radial = 0.0f;

    if ((rd.y > -1.0e-5f) && (rd.y < 1.0e-5f))
    {
        return;
    }
    t = (y - ro.y) / rd.y;
    p = v3_add(ro, v3_scale(rd, t));
    radial = (p.x * p.x) + (p.z * p.z);
    if (radial <= (radius * radius))
    {
        rt_commit(best, t, p, normal, mat, local);
    }
}

static void rt_cone_root(rt_hit_t *best, vec3_t ro, vec3_t rd, float t, float yb, float ya, float k,
                         const rt_mat_t *mat)
{
    vec3_t p = {0};
    vec3_t n = {0};
    float rise = 0.0f;

    p = v3_add(ro, v3_scale(rd, t));
    if ((p.y < yb) || (p.y > ya))
    {
        return;
    }
    rise = ya - p.y;
    n = v3_norm(v3(p.x, (k * k) * rise, p.z));
    rt_commit(best, t, p, n, mat, true);
}

/* Reason: cone quadratic stays off the trace frame so MinSizeRel stays under the stack cap. */
static __attribute__((noinline)) void rt_cone(rt_hit_t *best, vec3_t ro, vec3_t rd, float yb,
                                              float ya, float radius, const rt_mat_t *mat)
{
    float height = ya - yb;
    float k = 0.0f;
    float h = 0.0f;
    float a = 0.0f;
    float b = 0.0f;
    float c = 0.0f;
    float t0 = 0.0f;
    float t1 = 0.0f;

    if (height < 1.0e-4f)
    {
        return;
    }
    k = radius / height;
    h = ya - ro.y;
    a = (rd.x * rd.x) + (rd.z * rd.z) - (k * k * rd.y * rd.y);
    b = (2.0f * ((ro.x * rd.x) + (ro.z * rd.z))) + (2.0f * k * k * h * rd.y);
    c = (ro.x * ro.x) + (ro.z * ro.z) - (k * k * h * h);
    rt_disk(best, ro, rd, yb, radius, v3(0.0f, -1.0f, 0.0f), mat, true);
    if (!rt_quad(a, b, c, &t0, &t1))
    {
        return;
    }
    rt_cone_root(best, ro, rd, t0, yb, ya, k, mat);
    rt_cone_root(best, ro, rd, t1, yb, ya, k, mat);
}

static __attribute__((noinline)) void rt_cylinder(rt_hit_t *best, vec3_t ro, vec3_t rd, float y0,
                                                  float y1, float radius, const rt_mat_t *mat)
{
    float a = (rd.x * rd.x) + (rd.z * rd.z);
    float b = 2.0f * ((ro.x * rd.x) + (ro.z * rd.z));
    float c = (ro.x * ro.x) + (ro.z * ro.z) - (radius * radius);
    float t0 = 0.0f;
    float t1 = 0.0f;
    float roots[2] = {0.0f, 0.0f};

    rt_disk(best, ro, rd, y1, radius, v3(0.0f, 1.0f, 0.0f), mat, true);
    if (!rt_quad(a, b, c, &t0, &t1))
    {
        return;
    }
    roots[0] = t0;
    roots[1] = t1;
    for (size_t i = 0u; i < 2u; i++)
    {
        vec3_t p = v3_add(ro, v3_scale(rd, roots[i]));
        vec3_t n = v3_norm(v3(p.x, 0.0f, p.z));

        if ((p.y >= y0) && (p.y <= y1))
        {
            rt_commit(best, roots[i], p, n, mat, true);
        }
    }
}

static void rt_spheres(rt_hit_t *best, vec3_t ro, vec3_t rd)
{
    for (size_t i = 0u; i < RT_SPHERE_COUNT; i++)
    {
        vec3_t oc = v3_sub(ro, g_spheres[i].center);
        float b = v3_dot(oc, rd);
        float c = v3_dot(oc, oc) - (g_spheres[i].radius * g_spheres[i].radius);
        float disc = (b * b) - c;
        float t = 0.0f;
        vec3_t p = {0};
        vec3_t n = {0};

        if (disc <= 0.0f)
        {
            continue;
        }
        t = -b - sqrtf(disc);
        p = v3_add(ro, v3_scale(rd, t));
        n = v3_scale(v3_sub(p, g_spheres[i].center), 1.0f / g_spheres[i].radius);
        rt_commit(best, t, p, n, g_spheres[i].mat, true);
    }
}

static __attribute__((noinline)) rt_hit_t rt_trace(vec3_t ro, vec3_t rd)
{
    rt_hit_t hit = {0};
    vec3_t ro_l = {0};
    vec3_t rd_l = {0};

    hit.t = RT_T_MAX;
    hit.hit = false;
    rt_disk(&hit, ro, rd, 0.0f, 80.0f, v3(0.0f, 1.0f, 0.0f), &g_mat_ice, false);

    ro_l = rt_to_local(ro);
    rd_l = rt_to_local(rd);
    rt_cylinder(&hit, ro_l, rd_l, 0.0f, 0.36f, 0.09f, &g_mat_trunk);
    rt_cone(&hit, ro_l, rd_l, 0.30f, 1.15f, 0.70f, &g_mat_leaf);
    rt_cone(&hit, ro_l, rd_l, 0.68f, 1.55f, 0.48f, &g_mat_leaf);
    rt_cone(&hit, ro_l, rd_l, 1.05f, 1.88f, 0.30f, &g_mat_leaf);
    rt_spheres(&hit, ro_l, rd_l);

    if (hit.hit && hit.local)
    {
        hit.pos = rt_to_world(hit.pos);
        hit.normal = v3_norm(rt_to_world(hit.normal));
    }
    if (hit.hit && (v3_dot(hit.normal, rd) > 0.0f))
    {
        hit.normal = v3_scale(hit.normal, -1.0f);
    }
    return hit;
}

/* Reason: four shadow rays plus a tangent frame must stay off the camera loop's stack. */
static __attribute__((noinline)) float rt_visibility(vec3_t pos, vec3_t normal, int taps)
{
    static const float k_tap[4][2] = {
        {0.86f, 0.18f},
        {-0.18f, 0.86f},
        {-0.86f, -0.18f},
        {0.18f, -0.86f},
    };
    vec3_t light = v3(RT_LIGHT_X, RT_LIGHT_Y, RT_LIGHT_Z);
    vec3_t axis = v3_sub(light, pos);
    float axis_len = sqrtf(v3_dot(axis, axis));
    vec3_t ldir = v3_scale(axis, 1.0f / axis_len);
    float ndotl = v3_dot(normal, ldir);
    vec3_t helper = {0};
    vec3_t tang = {0};
    vec3_t bitang = {0};
    vec3_t origin = {0};
    float vis = 0.0f;
    int count = taps;
    int i = 0;

    if ((ndotl <= 0.0f) || (axis_len < 1.0e-4f))
    {
        return 0.0f;
    }
    helper = (fabsf(ldir.y) < 0.85f) ? v3(0.0f, 1.0f, 0.0f) : v3(1.0f, 0.0f, 0.0f);
    tang = v3_norm(v3_cross(helper, ldir));
    bitang = v3_cross(ldir, tang);
    origin = v3_add(pos, v3_scale(normal, 0.004f));
    if (count < 1)
    {
        count = 1;
    }
    if (count > 4)
    {
        count = 4;
    }
    for (i = 0; i < count; i++)
    {
        vec3_t sample = v3_add(light, v3_add(v3_scale(tang, k_tap[i][0] * RT_LIGHT_R),
                                             v3_scale(bitang, k_tap[i][1] * RT_LIGHT_R)));
        vec3_t delta = v3_sub(sample, origin);
        float dist = sqrtf(v3_dot(delta, delta));
        vec3_t dir = v3_scale(delta, 1.0f / dist);
        rt_hit_t block = {0};

        if (v3_dot(dir, normal) <= 0.0f)
        {
            continue;
        }
        block = rt_trace(origin, dir);
        if (!(block.hit && (block.t < dist)))
        {
            vis += 1.0f;
        }
    }
    return (vis / (float)count) * ndotl;
}

static __attribute__((noinline)) vec3_t rt_direct(const rt_hit_t *hit, int taps)
{
    float ndotl = rt_visibility(hit->pos, hit->normal, taps);
    vec3_t light_col = v3(2.90f, 2.10f, 1.15f);
    vec3_t fill_col = v3(0.18f, 0.28f, 0.55f);
    float up = clampf((hit->normal.y * 0.5f) + 0.5f, 0.0f, 1.0f);
    float diffuse_w = (1.0f - hit->mat->metallic) * (1.0f - (0.35f * hit->mat->spec_bias));
    float fill_w = (0.40f + (0.60f * up)) * (1.0f - (0.55f * hit->mat->metallic));
    vec3_t sun = v3_scale(v3_mul(hit->mat->albedo, light_col), ndotl * diffuse_w);
    vec3_t fill = v3_scale(v3_mul(hit->mat->albedo, fill_col), fill_w);

    return v3_add(sun, fill);
}

static float rt_spec_prob(const rt_hit_t *hit, vec3_t rd)
{
    float ndv = clampf(-v3_dot(hit->normal, rd), 0.0f, 1.0f);
    float m = 1.0f - ndv;
    float m2 = m * m;
    float fres = 0.04f + (0.96f * m2 * m2 * m);
    float dielec = hit->mat->spec_bias + ((1.0f - hit->mat->spec_bias) * fres);
    float p = hit->mat->metallic + ((1.0f - hit->mat->metallic) * dielec);
    return clampf(p, 0.0f, 0.98f);
}

/* Reason: the highlight is a few pixels wide at 65x65; keep it off the shade stack. */
static __attribute__((noinline)) vec3_t rt_glint(const rt_hit_t *hit, vec3_t rd)
{
    vec3_t light = v3(RT_LIGHT_X, RT_LIGHT_Y, RT_LIGHT_Z);
    vec3_t ldir = {0};
    vec3_t halfv = {0};
    float ndotl = 0.0f;
    float ndoth = 0.0f;
    float lobe = 0.0f;
    vec3_t white = v3(1.0f, 1.0f, 1.0f);
    vec3_t tint = {0};

    if (hit->mat->metallic < 0.50f)
    {
        return v3(0.0f, 0.0f, 0.0f);
    }
    ldir = v3_norm(v3_sub(light, hit->pos));
    halfv = v3_norm(v3_add(ldir, v3_scale(rd, -1.0f)));
    ndotl = clampf(v3_dot(hit->normal, ldir), 0.0f, 1.0f);
    ndoth = clampf(v3_dot(hit->normal, halfv), 0.0f, 1.0f);
    lobe = powf(ndoth, 22.0f) * ndotl;
    tint = v3_add(v3_scale(hit->mat->albedo, 0.40f), v3_scale(white, 0.60f));
    return v3_scale(tint, lobe * 8.0f);
}

/* Reason: the reflection ray must not merge into the per-pixel camera loop. */
static __attribute__((noinline)) rt_sample_t rt_shade_ray(vec3_t ro, vec3_t rd)
{
    rt_sample_t out = {0};
    rt_hit_t h1 = rt_trace(ro, rd);

    if (!h1.hit)
    {
        out.linear = rt_sky(rd);
        return out;
    }

    {
        float p = rt_spec_prob(&h1, rd);
        float rough = 0.80f * h1.mat->roughness;
        vec3_t lit = rt_direct(&h1, 4);
        vec3_t refl = v3_sub(rd, v3_scale(h1.normal, 2.0f * v3_dot(rd, h1.normal)));
        vec3_t bdir = v3_norm(v3_add(v3_scale(refl, 1.0f - rough), v3_scale(h1.normal, rough)));
        vec3_t origin = v3_add(h1.pos, v3_scale(h1.normal, 0.004f));
        rt_hit_t h2 = {0};
        vec3_t bounced = {0};
        vec3_t white = v3(1.0f, 1.0f, 1.0f);
        vec3_t spec = v3_add(v3_scale(h1.mat->albedo, h1.mat->metallic),
                             v3_scale(white, 1.0f - h1.mat->metallic));
        vec3_t mirror = {0};

        if (v3_dot(bdir, h1.normal) <= 0.0f)
        {
            bdir = h1.normal;
        }
        h2 = rt_trace(origin, bdir);
        if (!h2.hit)
        {
            bounced = rt_sky(bdir);
        }
        else
        {
            bounced = v3_add(h2.mat->emission, rt_direct(&h2, 1));
        }
        /* Replace diffuse with the mirror term. Adding it on top of bright ice hides the tree. */
        mirror = v3_mul(spec, bounced);
        out.linear =
            v3_add(h1.mat->emission,
                   v3_add(v3_add(v3_scale(lit, 1.0f - p), v3_scale(mirror, p)), rt_glint(&h1, rd)));
        out.normal = h1.normal;
        out.inv_depth = 1.0f / (1.0f + (0.25f * h1.t));
    }
    return out;
}

static vec3_t rt_tonemap(vec3_t c)
{
    vec3_t mapped = v3(c.x / (1.0f + c.x), c.y / (1.0f + c.y), c.z / (1.0f + c.z));
    float y = (0.25f * mapped.x) + (0.65f * mapped.y) + (0.10f * mapped.z);
    const float sat = 1.40f;
    vec3_t out = v3_add(v3_scale(v3(y, y, y), 1.0f - sat), v3_scale(mapped, sat));

    return v3(clampf(out.x, 0.0f, 1.0f), clampf(out.y, 0.0f, 1.0f), clampf(out.z, 0.0f, 1.0f));
}

static int8_t rt_quant(float x)
{
    float qf = (x / RT_Q_IN_SCALE) + (float)RT_Q_IN_ZP;
    int q = (int)(qf + ((qf >= 0.0f) ? 0.5f : -0.5f));

    if (q < -128)
    {
        q = -128;
    }
    else if (q > 127)
    {
        q = 127;
    }
    return (int8_t)q;
}

static rt_cam_t rt_camera(void)
{
    rt_cam_t cam = {0};
    vec3_t target = v3(0.0f, 0.90f, 0.0f);

    cam.pos = v3(0.28f, 1.28f, 3.25f);
    cam.fwd = v3_norm(v3_sub(target, cam.pos));
    cam.right = v3_norm(v3_cross(cam.fwd, v3(0.0f, 1.0f, 0.0f)));
    cam.up = v3_cross(cam.right, cam.fwd);
    return cam;
}

static vec3_t rt_primary_dir(const rt_cam_t *cam, float px, float py)
{
    vec3_t offset = v3_add(v3_scale(cam->right, px * RT_FOV), v3_scale(cam->up, py * RT_FOV));
    return v3_norm(v3_add(cam->fwd, offset));
}

void rt_scene_render_1spp(int8_t *gbuf_out, float time_s, uint32_t frame_idx)
{
    rt_cam_t cam = rt_camera();

    (void)frame_idx;
    rt_prepare_geometry();
    rt_set_spin(time_s);
    for (uint32_t y = 0u; y < RT_LOW_H; y++)
    {
        float py = 1.0f - (2.0f * (((float)y + 0.5f) / (float)RT_LOW_H));

        for (uint32_t x = 0u; x < RT_LOW_W; x++)
        {
            float px = (2.0f * (((float)x + 0.5f) / (float)RT_LOW_W)) - 1.0f;
            vec3_t rd = rt_primary_dir(&cam, px, py);
            rt_sample_t s = rt_shade_ray(cam.pos, rd);
            vec3_t rgb = rt_tonemap(s.linear);
            int8_t *dst = &gbuf_out[(((size_t)y * RT_LOW_W) + x) * RT_GBUF_CHANNELS];

            dst[0] = rt_quant(rgb.x);
            dst[1] = rt_quant(rgb.y);
            dst[2] = rt_quant(rgb.z);
            dst[3] = rt_quant(s.normal.x);
            dst[4] = rt_quant(s.normal.y);
            dst[5] = rt_quant(s.inv_depth);
        }
    }
}

#ifdef RT_SCENE_HOST

void rt_scene_render_gbuf_f32(float *gbuf_out, float time_s, uint32_t frame_idx)
{
    rt_cam_t cam = rt_camera();

    (void)frame_idx;
    rt_prepare_geometry();
    rt_set_spin(time_s);
    for (uint32_t y = 0u; y < RT_LOW_H; y++)
    {
        float py = 1.0f - (2.0f * (((float)y + 0.5f) / (float)RT_LOW_H));

        for (uint32_t x = 0u; x < RT_LOW_W; x++)
        {
            float px = (2.0f * (((float)x + 0.5f) / (float)RT_LOW_W)) - 1.0f;
            vec3_t rd = rt_primary_dir(&cam, px, py);
            rt_sample_t s = rt_shade_ray(cam.pos, rd);
            vec3_t rgb = rt_tonemap(s.linear);
            float *dst = &gbuf_out[(((size_t)y * RT_LOW_W) + x) * RT_GBUF_CHANNELS];

            dst[0] = rgb.x;
            dst[1] = rgb.y;
            dst[2] = rgb.z;
            dst[3] = s.normal.x;
            dst[4] = s.normal.y;
            dst[5] = s.inv_depth;
        }
    }
}

void rt_scene_render_target_f32(float *rgb_out, float time_s, int spp)
{
    rt_cam_t cam = rt_camera();
    int samples = (spp < 1) ? 1 : spp;

    rt_prepare_geometry();
    rt_set_spin(time_s);
    for (uint32_t y = 0u; y < RT_OUT_H; y++)
    {
        float py = 1.0f - (2.0f * (((float)y + 0.5f) / (float)RT_OUT_H));

        for (uint32_t x = 0u; x < RT_OUT_W; x++)
        {
            float px = (2.0f * (((float)x + 0.5f) / (float)RT_OUT_W)) - 1.0f;
            vec3_t acc = v3(0.0f, 0.0f, 0.0f);
            vec3_t rgb = {0};
            float *dst = &rgb_out[(((size_t)y * RT_OUT_W) + x) * 3u];

            for (int s = 0; s < samples; s++)
            {
                uint32_t rng =
                    ((x * 73856093u) ^ (y * 19349663u) ^ (((uint32_t)s + 1u) * 83492791u)) | 1u;
                float jx = (rt_rand01(&rng) - 0.5f) * (2.0f / (float)RT_OUT_W);
                float jy = (rt_rand01(&rng) - 0.5f) * (2.0f / (float)RT_OUT_H);
                vec3_t rd = rt_primary_dir(&cam, px + jx, py + jy);
                rt_sample_t sample = rt_shade_ray(cam.pos, rd);

                acc = v3_add(acc, sample.linear);
            }
            rgb = rt_tonemap(v3_scale(acc, 1.0f / (float)samples));
            dst[0] = clampf(rgb.x, 0.0f, 1.0f);
            dst[1] = clampf(rgb.y, 0.0f, 1.0f);
            dst[2] = clampf(rgb.z, 0.0f, 1.0f);
        }
    }
}

static int rt_fail(const char *msg)
{
    (void)fprintf(stderr, "rt_scene: %s\n", msg);
    return 1;
}

static int rt_self_check(void)
{
    rt_hit_t ice = {0};
    rt_hit_t tree = {0};
    int8_t *a = NULL;
    int8_t *b = NULL;
    int differ = 0;
    float bottom = 0.0f;
    float *target = NULL;

    rt_prepare_geometry();
    rt_set_spin(0.0f);
    ice = rt_trace(v3(1.6f, 1.0f, 1.2f), v3(0.0f, -1.0f, 0.0f));
    if (!ice.hit || (ice.mat != &g_mat_ice))
    {
        return rt_fail("ice ray missed");
    }
    tree = rt_trace(v3(0.0f, 0.80f, 2.6f), v3_norm(v3(0.0f, -0.05f, -1.0f)));
    if (!tree.hit || (tree.mat != &g_mat_leaf))
    {
        return rt_fail("foliage ray missed");
    }

    a = (int8_t *)calloc(RT_GBUF_SIZE, 1u);
    b = (int8_t *)calloc(RT_GBUF_SIZE, 1u);
    if ((a == NULL) || (b == NULL))
    {
        free(a);
        free(b);
        return rt_fail("oom");
    }
    rt_scene_render_1spp(a, 0.0f, 1u);
    rt_scene_render_1spp(b, 1.4f, 1u);
    for (size_t i = 0u; i < RT_GBUF_SIZE; i++)
    {
        if (a[i] != b[i])
        {
            differ = 1;
            break;
        }
    }
    free(a);
    free(b);
    if (differ == 0)
    {
        return rt_fail("spin did not change the g-buffer");
    }

    target = (float *)calloc((size_t)RT_OUT_W * RT_OUT_H * 3u, sizeof(float));
    if (target == NULL)
    {
        return rt_fail("oom");
    }
    rt_scene_render_target_f32(target, 0.3f, 1);
    for (uint32_t x = 0u; x < RT_OUT_W; x++)
    {
        float *p = &target[((((size_t)RT_OUT_H - 4u) * RT_OUT_W) + x) * 3u];
        bottom += p[0] + p[1] + p[2];
    }
    bottom /= (float)RT_OUT_W * 3.0f;
    free(target);
    if (!(bottom > 0.35f))
    {
        return rt_fail("ice band is not bright");
    }
    return 0;
}

static int rt_write_dataset(const char *dir, int n_angles, int n_seeds, int spp)
{
    char path_in[512];
    char path_tg[512];
    FILE *in_fp = NULL;
    FILE *tg_fp = NULL;
    float *gbuf = NULL;
    float *rgb = NULL;
    int rc = 0;

    if ((n_angles < 1) || (n_seeds < 1) || (spp < 1))
    {
        return rt_fail("bad gen args");
    }
    if ((snprintf(path_in, sizeof(path_in), "%s/inputs_f32.bin", dir) < 0) ||
        (snprintf(path_tg, sizeof(path_tg), "%s/targets_f32.bin", dir) < 0))
    {
        return rt_fail("path");
    }
    in_fp = fopen(path_in, "wb");
    tg_fp = fopen(path_tg, "wb");
    gbuf = (float *)calloc(RT_GBUF_SIZE, sizeof(float));
    rgb = (float *)calloc((size_t)RT_OUT_W * RT_OUT_H * 3u, sizeof(float));
    if ((in_fp == NULL) || (tg_fp == NULL) || (gbuf == NULL) || (rgb == NULL))
    {
        rc = rt_fail("open");
    }
    else
    {
        for (unsigned i = 0u; (rc == 0) && (i < (unsigned)n_angles); i++)
        {
            /* Reason: parser already rejects n_angles < 1; taint analysis does not track that. */
            /* NOLINTNEXTLINE(clang-analyzer-optin.taint.TaintedDiv) */
            float time_s = ((float)i / (float)n_angles) * ((2.0f * RT_PI) / RT_SPIN);

            rt_scene_render_target_f32(rgb, time_s, spp);
            for (int s = 0; (rc == 0) && (s < n_seeds); s++)
            {
                rt_scene_render_gbuf_f32(gbuf, time_s, (uint32_t)s + 1u);
                if (fwrite(gbuf, sizeof(float), RT_GBUF_SIZE, in_fp) != RT_GBUF_SIZE)
                {
                    rc = rt_fail("write input");
                }
                else if (fwrite(rgb, sizeof(float), (size_t)RT_OUT_W * RT_OUT_H * 3u, tg_fp) !=
                         ((size_t)RT_OUT_W * RT_OUT_H * 3u))
                {
                    rc = rt_fail("write target");
                }
            }
            if ((rc == 0) && (((i & 15u) == 0u) || ((int)i + 1 == n_angles)))
            {
                (void)fprintf(stderr, "gen %u/%d\n", i + 1u, n_angles);
            }
        }
    }
    if (in_fp != NULL)
    {
        (void)fclose(in_fp);
    }
    if (tg_fp != NULL)
    {
        (void)fclose(tg_fp);
    }
    free(gbuf);
    free(rgb);
    return rc;
}

static int rt_preview(void)
{
    static const char k_ramp[] = " .:-=+*#%@";
    int8_t *q = (int8_t *)calloc(RT_GBUF_SIZE, 1u);

    if (q == NULL)
    {
        return rt_fail("oom");
    }
    rt_scene_render_1spp(q, 0.4f, 1u);
    for (uint32_t y = 0u; y < RT_LOW_H; y += 2u)
    {
        for (uint32_t x = 0u; x < RT_LOW_W; x++)
        {
            int8_t *p = &q[(((size_t)y * RT_LOW_W) + x) * RT_GBUF_CHANNELS];
            float r = ((float)p[0] - (float)RT_Q_IN_ZP) * RT_Q_IN_SCALE;
            float g = ((float)p[1] - (float)RT_Q_IN_ZP) * RT_Q_IN_SCALE;
            float b = ((float)p[2] - (float)RT_Q_IN_ZP) * RT_Q_IN_SCALE;
            float yv = clampf((0.25f * r) + (0.65f * g) + (0.10f * b), 0.0f, 1.0f);
            size_t idx = (size_t)(yv * 9.0f);

            (void)fputc(k_ramp[idx], stdout);
        }
        (void)fputc('\n', stdout);
    }
    free(q);
    return 0;
}

static int rt_parse_positive(const char *text, int *out)
{
    char *end = NULL;
    long value = 0;

    errno = 0;
    value = strtol(text, &end, 10);
    if ((end == text) || (*end != '\0') || (errno != 0) || (value < 1) || (value > 1000000L))
    {
        return -1;
    }
    *out = (int)value;
    return 0;
}

int main(int argc, char **argv)
{
    if ((argc == 6) && (strcmp(argv[1], "gen") == 0))
    {
        int n_angles = 0;
        int n_seeds = 0;
        int spp = 0;

        if ((rt_parse_positive(argv[3], &n_angles) != 0) ||
            (rt_parse_positive(argv[4], &n_seeds) != 0) || (rt_parse_positive(argv[5], &spp) != 0))
        {
            (void)fprintf(stderr, "usage: rt_scene [preview | gen DIR ANGLES SEEDS SPP]\n");
            return 2;
        }
        return rt_write_dataset(argv[2], n_angles, n_seeds, spp);
    }
    if ((argc == 2) && (strcmp(argv[1], "preview") == 0))
    {
        return rt_preview();
    }
    if (argc != 1)
    {
        (void)fprintf(stderr, "usage: rt_scene [preview | gen DIR ANGLES SEEDS SPP]\n");
        return 2;
    }
    return rt_self_check();
}

#endif /* RT_SCENE_HOST */
