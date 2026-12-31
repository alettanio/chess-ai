struct ObjectData {
    vec3 position; float radius;
    vec3 rotation; uint texturePair;
    vec3 scale; uint selected;
};
layout(std430, set = 0, binding = 1) readonly buffer ObjectBuffer { ObjectData objects[]; };

mat3 rotationMatrix(vec3 deg) {
    vec3 a = radians(deg), c = cos(a), s = sin(a);
    mat3 rx = mat3(1,0,0, 0,c.x,s.x, 0,-s.x,c.x);
    mat3 ry = mat3(c.y,0,-s.y, 0,1,0, s.y,0,c.y);
    mat3 rz = mat3(c.z,s.z,0, -s.z,c.z,0, 0,0,1);
    return rz * ry * rx;
}
