import vtk, os, sys
from bracelet import parts  # noqa: colours

MESH = os.path.join(os.path.dirname(__file__), "out", "mesh")
OUT = os.path.join(os.path.dirname(__file__), "out")

EXPLODE = {"strap_hemp": -10, "bottom_shell": -4, "teg_plate": 0, "supercap_1F": 0, "pcb": 8, "lora_module": 8,
           "tact_switch": 8, "led_pipe": 26, "button_cap": 34, "heatsink": 20, "top_cover": 50}


def render(fname, view, exploded=False, hide=(), size=(1600, 1100), cut=False):
    ren = vtk.vtkRenderer(); ren.SetBackground(1, 1, 1); ren.SetBackground2(0.90, 0.93, 0.97); ren.GradientBackgroundOn()
    win = vtk.vtkRenderWindow(); win.SetOffScreenRendering(1); win.AddRenderer(ren); win.SetSize(*size)
    win.SetMultiSamples(8)
    for name, (_, col) in parts.items():
        if name in hide:
            continue
        r = vtk.vtkSTLReader(); r.SetFileName(os.path.join(MESH, f"{name}.stl"))
        src = r
        if exploded:
            tf = vtk.vtkTransform(); tf.Translate(0, 0, EXPLODE.get(name, 0))
            f = vtk.vtkTransformPolyDataFilter(); f.SetInputConnection(r.GetOutputPort()); f.SetTransform(tf); src = f
        if cut:
            plane = vtk.vtkPlane(); plane.SetOrigin(0, 0.01, 0); plane.SetNormal(0, 1, 0)
            clip = vtk.vtkClipPolyData(); clip.SetInputConnection(src.GetOutputPort()); clip.SetClipFunction(plane)
            src = clip
        n = vtk.vtkPolyDataNormals(); n.SetInputConnection(src.GetOutputPort()); n.SetFeatureAngle(35)
        m = vtk.vtkPolyDataMapper(); m.SetInputConnection(n.GetOutputPort())
        a = vtk.vtkActor(); a.SetMapper(m)
        p = a.GetProperty(); p.SetColor(*col); p.SetSpecular(0.25); p.SetSpecularPower(30); p.SetDiffuse(0.85); p.SetAmbient(0.18)
        if name == "heatsink":
            p.SetSpecular(0.6); p.SetSpecularPower(60)
        ren.AddActor(a)
    cam = ren.GetActiveCamera()
    cam.SetFocalPoint(*view["focal"]); cam.SetPosition(*view["pos"]); cam.SetViewUp(*view.get("up", (0, 0, 1)))
    ren.ResetCamera(); cam.Zoom(view.get("zoom", 1.0))
    light = vtk.vtkLight(); light.SetPosition(60, -80, 120); light.SetFocalPoint(0, 0, 0); light.SetIntensity(0.55); ren.AddLight(light)
    l2 = vtk.vtkLight(); l2.SetPosition(-40, -60, -120); l2.SetFocalPoint(0, 0, 0); l2.SetIntensity(0.45); ren.AddLight(l2)
    win.Render()
    w2i = vtk.vtkWindowToImageFilter(); w2i.SetInput(win); w2i.Update()
    wr = vtk.vtkPNGWriter(); wr.SetFileName(os.path.join(OUT, fname)); wr.SetInputConnection(w2i.GetOutputPort()); wr.Write()


render("render_assembled.png", {"focal": (0, 0, -22), "pos": (120, -150, 95), "zoom": 1.1})
render("render_capsule_top.png", {"focal": (0, 0, 7), "pos": (70, -90, 110), "zoom": 1.5}, hide=("strap_hemp",))
render("render_exploded.png", {"focal": (0, 0, 8), "pos": (140, -170, 80), "zoom": 1.1}, exploded=True, hide=("strap_hemp",), size=(1200, 1400))
render("render_section.png", {"focal": (0, 0, 7), "pos": (0, -160, 30), "zoom": 1.6}, hide=("strap_hemp",), cut=True)
render("render_skin_side.png", {"focal": (0, 0, 5), "pos": (60, -70, -110), "zoom": 1.15}, hide=("strap_hemp",))
print("rendered")
