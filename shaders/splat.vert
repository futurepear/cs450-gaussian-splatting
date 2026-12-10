#version 430 core

struct Gaussian {
    vec4 position;
    vec4 scale;
    vec4 rotation;
    vec4 color; 
};

layout(std430, binding = 0) readonly buffer GaussianBuffer {
    Gaussian gaussians[];
};

uniform mat4 view;
uniform mat4 projection;
uniform vec2 screenSize;

out vec2 localPos;
out vec4 color;
flat out mat2 invCov2d;

const vec2 corners[4] = vec2[](
    vec2(-1, -1),
    vec2( 1, -1),
    vec2(-1,  1),
    vec2( 1,  1)
);

mat3 quatToMat3(vec4 q) {
    float x = q.x;
    float y = q.y;
    float z = q.z;
    float w = q.w;

    return mat3(
        1.0 - 2.0*(y*y + z*z),
        2.0*(x*y + w*z),
        2.0*(x*z - w*y),

        2.0*(x*y - w*z),
        1.0 - 2.0*(x*x + z*z),
        2.0*(y*z + w*x),

        2.0*(x*z + w*y),
        2.0*(y*z - w*x),
        1.0 - 2.0*(x*x + y*y)
    );
}

void main() {
    Gaussian g = gaussians[gl_InstanceID];
    vec2 corner = corners[gl_VertexID];

    vec4 center4d = projection * view *  vec4(g.position.xyz, 1.0);

    vec3 p = (view * vec4(g.position.xyz, 1.0)).xyz; //camera space
    float x = p.x;
    float y = p.y;
    float z = -p.z;

    // half-fov tangents straight from the projection matrix
    float tanFovX = 1.0 / projection[0][0];
    float tanFovY = 1.0 / projection[1][1];

    // cull gaussians too close to the camera, or whose center is well outside the frustum
    // (same 0.2 near / 1.3x frustum margin as the reference 3DGS rasterizer)
    if (z <= 0.2 ||
        abs(x / z) > 1.3 * tanFovX ||
        abs(y / z) > 1.3 * tanFovY) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        return;
    }

    mat3 S = mat3(1.0);
    S[0][0] = g.scale[0]; 
    S[1][1] = g.scale[1];
    S[2][2] = g.scale[2];

    mat3 R = quatToMat3(normalize(g.rotation));    

    mat3 cov3d = R * S * transpose(S) * transpose(R);

    float fx = projection[0][0] * screenSize.x / 2.0;
    float fy = projection[1][1] * screenSize.y / 2.0;
    // clamp x/z, y/z before building the jacobian: the linearization explodes for
    // gaussians near the edge of the view and turns them into screen-covering blobs
    float limX = 1.3 * tanFovX;
    float limY = 1.3 * tanFovY;
    float tx = clamp(x / z, -limX, limX) * z;
    float ty = clamp(y / z, -limY, limY) * z;

    //jacobian thing
    mat3x2 J = mat3x2(
        fx / z, 0.0,
        0.0,    fy / z,
        fx*tx/(z*z), fy*ty/(z*z)
    );

    mat3 W = mat3(view);
  
    mat2 cov2d = J * W * cov3d * transpose(W) * transpose(J);
    cov2d += mat2(0.3);
    invCov2d = inverse(cov2d);

    //calculate the eignvalue of it to get size of the quad
    float a = cov2d[0][0];
    float b = cov2d[0][1];
    float c = cov2d[1][1];

    float eigenvalue = (a+c+sqrt((a-c)*(a-c)+4 * b * b)) / 2.0;

    float radius = ceil(3.0*sqrt(eigenvalue));//bounding radius

    // skip invisible / degenerate splats
    if (g.color.a < 1.0 / 255.0 || determinant(cov2d) <= 0.0) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        return;
    }
    
    vec2 offset = corner * radius * 2.0 / screenSize;

    gl_Position = center4d;
    gl_Position.xy += offset * center4d.w;

    localPos = corner * radius;
    color = g.color; 
}