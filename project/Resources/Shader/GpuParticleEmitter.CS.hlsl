#include "GpuParticle.hlsli"

ConstantBuffer<EmitterForGPU> gEmitter : register(b0);
RWStructuredBuffer<GPUParticle> gParticles : register(u0);
RWStructuredBuffer<uint> gFreeList : register(u1);
RWStructuredBuffer<int> gFreeListTop : register(u2);

[numthreads(64, 1, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= gEmitter.emitCount)
        return;

    // 空き番号を取り出す（top には「引く前の値」が入る）
    int top;
    InterlockedAdd(gFreeListTop[0], -1, top);
    if (top < 0)
    {
        // 空きが無かった。引いた分を戻して終わる
        InterlockedAdd(gFreeListTop[0], 1);
        return;
    }
    uint index = gFreeList[top];

    uint seed = PCGHash(id.x ^ gEmitter.randomSeed);

    float speed = lerp(gEmitter.speed.x, gEmitter.speed.y, Random01(seed));

    // ---- 出る場所（offset）と飛ぶ向き（dir）を形で決める ----
    // 向きは基本「direction を軸に、半角 spreadAngle の円錐の中」（0 = まっすぐ、π = 全方向）
    float3 offset = float3(0, 0, 0);
    float3 dir = RandomInCone(gEmitter.direction, gEmitter.spreadAngle, seed);

    switch (gEmitter.shape)
    {
        case 1: // 球：球の中から
            offset = RandomInSphere(seed) * gEmitter.radius;
            break;
        case 2: // 箱：箱の中から（boxSize は全体の大きさ。ワールド軸のまま）
            offset = (float3(Random01(seed), Random01(seed), Random01(seed)) - 0.5) * gEmitter.boxSize;
            break;
        case 3: // 円錐：底の円から出て、外側ほど外向きに傾く
        {
            float r;
            float3 disk = RandomInDisk(gEmitter.direction, seed, r);
            offset = disk * gEmitter.radius;
            float3 outward = (r > 1e-4) ? disk / r : float3(0, 0, 0);
            float angle = gEmitter.spreadAngle * r; // 中心はまっすぐ、ふちは広がり角度ぶん傾く
            dir = normalize(gEmitter.direction * cos(angle) + outward * sin(angle));
            break;
        }
        default: // 0：点
            break;
    }

    GPUParticle p = (GPUParticle) 0;
    p.position = gEmitter.position + offset;
    p.velocity = dir * speed;
    p.lifeTime = lerp(gEmitter.lifeTime.x, gEmitter.lifeTime.y, Random01(seed));
    p.age = 0.0;
    p.color = float4(1, 1, 1, 1);
    p.size = lerp(gEmitter.startSize.x, gEmitter.startSize.y, Random01(seed));
    p.rotation = Random01(seed) * 6.2831853; // 0〜2π
    p.rotationSpeed = (Random01(seed) * 2.0 - 1.0) * 3.0; // -3〜3 rad/s（後でエディタの項目にする）
    p.alive = 1.0;
    gParticles[index] = p;
}