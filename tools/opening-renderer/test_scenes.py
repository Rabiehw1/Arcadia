"""Run all 1,620 distinct startup frames through OpenGL in headless Mesa."""
import moderngl
import numpy as np
from generate import banks, info, shader, hosts

ctx = moderngl.create_standalone_context(backend='egl')
surface = ctx.simple_framebuffer((320, 180), components=3)
surface.use()
vertex = """#version 330
out vec2 uv;
void main() {
    uv=vec2((gl_VertexID<<1)&2,gl_VertexID&2);
    gl_Position=vec4(uv*2.-1.,0.,1.);
}"""
assert sorted(info) == sorted(name for names in hosts.values() for name in names)
for key in ['Power-On', *info]:
    program = ctx.program(vertex_shader=vertex, fragment_shader=shader(key))
    mesh = ctx.vertex_array(program, [])
    textures = []
    if key in info:
        with (banks/(key+'.bin')).open('rb') as stream:
            for unit, (name, w, h, channels) in enumerate(info[key]):
                tex = ctx.texture((w,h), channels, stream.read(w*h*channels), alignment=1)
                tex.repeat_x = tex.repeat_y = False
                tex.use(unit)
                textures.append(tex)
                program[name] = unit
            assert not stream.read(), key

    def sample(i):
        program['uTime'] = i/30.
        mesh.render(vertices=3)
        return np.frombuffer(surface.read(components=3), dtype=np.uint8).reshape(180,320,3)

    count = 120 if key == 'Power-On' else 150
    frames = [sample(i) for i in range(count)]
    assert frames[0].mean() < 2 and frames[-1].mean() < 2, key
    assert frames[90].mean() > 2 and frames[90].max() > 120, key
    assert np.array_equal(sample(90),frames[90]), key
    if key == 'Power-On':
        title = [frames[i][112:128,112:208].mean() for i in (56,58,60,61,66)]
        assert title[0] > title[1] < title[2] > title[3] < title[4]
    else:
        assert frames[110][130:176,60:260].max() > 130, key
        assert len({frame.tobytes() for frame in frames[:90]}) > 45, key
    assert ctx.error == 'GL_NO_ERROR', key
    for tex in textures:
        tex.release()
    mesh.release()
    program.release()
    print(key, count, 'frames verified')
