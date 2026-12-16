// Project 1 - Interactive 2D Geometry (SDL3 + OpenGL 3.2)
// Built on the course's squareStarter.cpp
//
// Mouse  drag inside a shape to move it, drag an edge to rotate it, drag a corner to resize it
//        Shift+click adds a shape to (or removes it from) the selection,
//        and dragging any selected shape moves all of them together
// Keys   R  reset                    N  new square           Delete  remove the selected shapes
//        A  select all               3 / 4  selected shapes become triangles / squares
//        T  next texture             B  brightening on/off   G  next background color
//        Space  start/stop the animation                     F  fullscreen      Esc or Q  quit
//
// The window can be resized to any shape and the squares stay square.

#include "glad/glad.h"  //Include order can matter here
#if defined(__APPLE__) || defined(__linux__)
 #include <SDL3/SDL.h>
 #include <SDL3/SDL_opengl.h>
#else
 #include <SDL.h>
 #include <SDL_opengl.h>
#endif
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include "pga.h"
using namespace std;

// Screen size (window coordinates, used for the mouse)
int screen_width = 800;
int screen_height = 800;

// The visible part of the world is [-view_x, view_x] x [-view_y, view_y]. The shorter side of the
// window always spans [-1, 1], so a square stays square however the window is stretched.
float view_x = 1, view_y = 1;

Point2D screen_origin = Point2D(0,0);

// pga.h has point + direction but not point - direction
inline Point2D operator-(Point2D p, Dir2D d){ return Point2D(p.x - d.x, p.y - d.y); }

//------------------------------------------------------------------------------------------- textures
struct Texture {
   string file;
   int w = 0, h = 0;
   vector<unsigned char> pixels;  // RGBA as read from the file, before brightening
   GLuint id = 0;
};

vector<Texture> textures = {{"test.ppm"}, {"goldy.ppm"}, {"brick.ppm"}, {"walle.ppm"}};
bool brighten = true;

// Reads an ASCII (P3) PPM file into img_data (RGBA). The first row of the file is the top of the image,
// and OpenGL puts the first row it gets at the bottom, so rows are stored bottom to top.
bool loadImage(const string& textureName, int& img_w, int& img_h, vector<unsigned char>& img_data){

   // Open the texture image file
   ifstream ppmFile(textureName.c_str());
   if (!ppmFile){
      printf("ERROR: Texture file '%s' not found.\n",textureName.c_str());
      return false;
   }

   // Check that this is an ASCII (P3) PPM file (i.e the first line is "P3")
   string PPM_style;
   ppmFile >> PPM_style;
   if (PPM_style != "P3") {
      printf("ERROR: PPM Type number is %s. Not an ASCII (P3) PPM file!\n",PPM_style.c_str());
      return false;
   }

   // Skip comment lines, which may come between the header values
   auto readInt = [&](int& value){
      ppmFile >> ws;
      while (ppmFile.peek() == '#'){ string comment; getline(ppmFile, comment); ppmFile >> ws; }
      ppmFile >> value;
   };

   // Read in the image dimensions (width, height) and check this is an 8-bit image
   int maximum;
   readInt(img_w); readInt(img_h); readInt(maximum);
   if (!ppmFile || img_w <= 0 || img_h <= 0 || maximum != 255) {
      printf("ERROR: %s should be an 8-bit P3 image (max value 255).\n",textureName.c_str());
      return false;
   }

   img_data.assign(4*img_w*img_h, 255);
   for (int i = 0; i < img_h; i++){
      for (int j = 0; j < img_w; j++){
         int r, g, b;
         ppmFile >> r >> g >> b;
         int indx = (img_h - 1 - i) * img_w * 4 + j * 4;
         img_data[indx] = r;     // Red
         img_data[indx + 1] = g; // Green
         img_data[indx + 2] = b; // Blue
      }
   }
   if (!ppmFile){
      printf("ERROR: %s ended before all %d pixels were read.\n",textureName.c_str(),img_w*img_h);
      return false;
   }
   return true;
}

// Brighten by 1.5x without changing the colors. All three channels of a pixel get the same factor,
// and the factor is lowered for pixels where the brightest channel would pass 255. Clamping each
// channel on its own would change the ratios between them and shift the hue of bright pixels.
vector<unsigned char> brightened(const vector<unsigned char>& img){
   vector<unsigned char> out(img);
   for (size_t i = 0; i < img.size(); i += 4){
      int brightest = max({img[i], img[i+1], img[i+2]});
      float factor = brightest > 0 ? min(1.5f, 255.f/brightest) : 1.f;
      for (int c = 0; c < 3; c++) out[i+c] = (unsigned char)min(255.f, img[i+c]*factor + 0.5f);
   }
   return out;
}

void uploadTexture(Texture& t){
   glBindTexture(GL_TEXTURE_2D, t.id);
   vector<unsigned char> data = brighten ? brightened(t.pixels) : t.pixels;
   glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, t.w, t.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data.data());
   glGenerateMipmap(GL_TEXTURE_2D);
}

// Textures load the first time a shape uses them (walle.ppm alone is 1.5 million numbers)
GLuint getTexture(int index){
   Texture& t = textures[index];
   if (t.id) return t.id;
   if (!loadImage(t.file, t.w, t.h, t.pixels)){
      t.w = t.h = 1; t.pixels = {255, 0, 255, 255};  // magenta marks a missing texture
   }
   printf("Loaded image %s (width=%d, height=%d)\n",t.file.c_str(),t.w,t.h);
   glGenTextures(1, &t.id);
   glBindTexture(GL_TEXTURE_2D, t.id);
   glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
   glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
   bool tiny = t.w <= 16 && t.h <= 16;  // keep the checkerboard crisp, smooth the photos
   glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, tiny ? GL_NEAREST : GL_LINEAR_MIPMAP_LINEAR);
   glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, tiny ? GL_NEAREST : GL_LINEAR);
   uploadTexture(t);
   return t.id;
}

//------------------------------------------------------------------------------------------- shapes
// Corners in the shape's own frame, counterclockwise, with texture coordinates
struct Corner { Point2D p; float u, v; };
const vector<Corner> squareCorners = {{Point2D(-0.3f,-0.3f),0,0}, {Point2D(0.3f,-0.3f),1,0},
                                      {Point2D(0.3f,0.3f),1,1}, {Point2D(-0.3f,0.3f),0,1}};
const vector<Corner> triangleCorners = {{Point2D(-0.3f,-0.1732f),0,0}, {Point2D(0.3f,-0.1732f),1,0},
                                        {Point2D(0.f,0.3464f),0.5f,1}};  // equilateral, centered

struct Shape {
   bool triangle = false;
   int texture = 0;
   Point2D pos, home;      // home is where 'r' puts it back
   float scale = 1, angle = 0;
   Dir2D velocity;         // used while animating
   float spin = 0;
   bool selected = false;

   // Where the shape was when the mouse was clicked
   Point2D clicked_pos;
   float clicked_angle = 0, clicked_size = 1;

   // Corners and edges in the world, updated by updateGeometry()
   vector<Point2D> pts;
   vector<Line2D> lines;

   const vector<Corner>& corners() const { return triangle ? triangleCorners : squareCorners; }
};

vector<Shape> shapes;

// Rotate, scale, and translate the corners with a PGA motor, then rebuild the edge lines
void updateGeometry(Shape& s){
   Dir2D disp = s.pos - screen_origin;
   Motor2D translate = Translator2D(disp);
   Motor2D rotate = Rotator2D(s.angle, s.pos);
   Motor2D movement = rotate*translate;
   const vector<Corner>& c = s.corners();
   s.pts.resize(c.size());
   s.lines.resize(c.size());
   for (size_t i = 0; i < c.size(); i++){
      Point2D p = c[i].p;
      s.pts[i] = transform(p.scale(s.scale), movement);
   }
   for (size_t i = 0; i < c.size(); i++) s.lines[i] = vee(s.pts[i], s.pts[(i+1)%c.size()]).normalized();
}

Shape makeShape(Point2D pos, int texture){
   static int count = 0;
   Shape s;
   s.pos = s.home = pos;
   s.texture = texture;
   // Each shape gets its own drift and spin for the animation
   float a = 0.7f + 2.1f*count;
   s.velocity = Dir2D(0.35f*cos(a), 0.28f*sin(a));
   s.spin = (count % 2 ? -0.6f : 0.8f);
   count++;
   updateGeometry(s);
   return s;
}

//------------------------------------------------------------------------------------------- picking
enum Grab { NONE, TRANSLATE, ROTATE, SCALE };

float shapeSize(const Shape& s){ return 0.6f*s.scale; }

float distToSegment(Point2D p, Point2D a, Point2D b){
   Dir2D ab = b - a, ap = p - a;
   float t = clamp((ap.x*ab.x + ap.y*ab.y)/ab.magnitudeSqr(), 0.f, 1.f);
   Point2D closest = a + Dir2D(ab.x*t, ab.y*t);
   return (p - closest).magnitude();
}

// A point is inside a convex shape when it is on the same side of every edge
bool pointInShape(const Shape& s, Point2D mouse_pos){
   int first = sign(vee(s.lines[0], mouse_pos));
   for (const Line2D& l : s.lines) if (sign(vee(l, mouse_pos)) != first) return false;
   return true;
}

// Corners resize, edges rotate, the inside translates. The corner and edge zones reach a little
// outside the shape so they are easy to grab, and shrink with the shape so a small one can still be moved.
Grab grabType(const Shape& s, Point2D m, int* which = nullptr){
   float cornerZone = min(0.09f, 0.25f*shapeSize(s));
   float edgeZone = min(0.045f, 0.12f*shapeSize(s));
   for (size_t i = 0; i < s.pts.size(); i++)
      if ((m - s.pts[i]).magnitude() < cornerZone){ if (which) *which = i; return SCALE; }
   for (size_t i = 0; i < s.pts.size(); i++)
      if (distToSegment(m, s.pts[i], s.pts[(i+1)%s.pts.size()]) < edgeZone){ if (which) *which = i; return ROTATE; }
   if (pointInShape(s, m)) return TRANSLATE;
   return NONE;
}

// Topmost shape (the last one drawn) under the mouse, or -1
int pickShape(Point2D m, Grab& grab, int& which){
   for (int i = (int)shapes.size() - 1; i >= 0; i--){
      grab = grabType(shapes[i], m, &which);
      if (grab != NONE) return i;
   }
   grab = NONE;
   return -1;
}

//------------------------------------------------------------------------------------------- mouse
// Helper variables for mouse interaction
Point2D clicked_mouse;
Point2D hover_mouse;
int active = -1;           // the shape the user grabbed
int active_part = 0;       // which corner or edge
bool do_translate = false;
bool do_rotate = false;
bool do_scale = false;

void mouseClicked(float m_x, float m_y, bool shift){
   do_translate = do_rotate = do_scale = false;
   clicked_mouse = Point2D(m_x,m_y);

   Grab grab;
   int hit = pickShape(clicked_mouse, grab, active_part);
   if (hit < 0){  // clicked empty space
      if (!shift) for (Shape& s : shapes) s.selected = false;
      active = -1;
      return;
   }
   if (shift){
      shapes[hit].selected = !shapes[hit].selected;
      if (!shapes[hit].selected){ active = -1; return; }
   }
   else if (!shapes[hit].selected){  // a plain click on an unselected shape selects only that shape
      for (Shape& s : shapes) s.selected = false;
      shapes[hit].selected = true;
   }
   active = hit;
   do_translate = grab == TRANSLATE;
   do_rotate = grab == ROTATE;
   do_scale = grab == SCALE;

   // Remember where every selected shape was, since all of them follow the drag
   for (Shape& s : shapes){
      s.clicked_pos = s.pos;
      s.clicked_angle = s.angle;
      s.clicked_size = s.scale;
   }
}

// The drag is measured on the shape that was grabbed, then applied to every selected shape.
// Everything is relative to the click, so nothing jumps when the mouse goes down.
void mouseDragged(float m_x, float m_y){
   if (active < 0) return;
   Point2D cur_mouse = Point2D(m_x,m_y);
   Shape& a = shapes[active];

   Dir2D disp = cur_mouse - clicked_mouse;
   float factor = 1, turn = 0;
   if (do_scale){
      float cur_dist = (cur_mouse - a.clicked_pos).magnitude();
      float init_dist = (clicked_mouse - a.clicked_pos).magnitude();
      if (init_dist > 0) factor = cur_dist / init_dist;
      factor = max(factor, 0.05f/a.clicked_size);  // don't let it shrink to nothing
   }
   if (do_rotate){
      Dir2D cur_dir = cur_mouse - a.clicked_pos;
      Dir2D init_dir = clicked_mouse - a.clicked_pos;
      float cur_angle = atan2(cur_dir.y, cur_dir.x);
      float init_angle = atan2(init_dir.y, init_dir.x);
      turn = init_angle - cur_angle;
   }

   for (Shape& s : shapes){
      if (!s.selected) continue;
      if (do_translate) s.pos = s.clicked_pos + disp;
      if (do_scale) s.scale = s.clicked_size * factor;
      if (do_rotate) s.angle = s.clicked_angle + turn;
      updateGeometry(s);
   }
}

//------------------------------------------------------------------------------------------- keys
void r_keyPressed(){
   cout << "The 'r' key was pressed" << endl;
   for (Shape& s : shapes){
      s.pos = s.home;
      s.scale = 1.0;
      s.angle = 0.0;
      updateGeometry(s);
   }
}

void addSquare(){
   // New squares go to spots around the first one so they don't land on top of each other
   const float spots[8][2] = {{-0.58f,0.5f}, {0.58f,0.5f}, {-0.58f,-0.5f}, {0.58f,-0.5f},
                              {0,0.62f}, {0,-0.62f}, {-0.7f,0}, {0.7f,0}};
   int n = shapes.size();
   Point2D pos(spots[(n - 1 + 8) % 8][0], spots[(n - 1 + 8) % 8][1]);
   for (Shape& s : shapes) s.selected = false;
   shapes.push_back(makeShape(pos, n % textures.size()));
   shapes.back().selected = true;
}

void removeSelected(){
   vector<Shape> kept;
   for (Shape& s : shapes) if (!s.selected) kept.push_back(s);
   if (kept.empty()){  // always keep one shape
      kept.push_back(shapes.front());
      kept[0].selected = false;
   }
   shapes = kept;
   active = -1;
}

// Keys that change the selected shapes act on all shapes when nothing is selected
template <class F> void forTargets(F f){
   bool any = false;
   for (Shape& s : shapes) any = any || s.selected;
   for (Shape& s : shapes) if (s.selected || !any) f(s);
}

//------------------------------------------------------------------------------------------- animation
bool animating = false;

// Drift and spin, bouncing off the window edges. The shape being dragged stays with the mouse.
void animate(float dt, bool dragging){
   for (Shape& s : shapes){
      if (dragging && s.selected) continue;
      s.pos = s.pos + Dir2D(s.velocity.x*dt, s.velocity.y*dt);
      s.angle += s.spin*dt;
      updateGeometry(s);
      float left = 1e9, right = -1e9, bottom = 1e9, top = -1e9;
      for (Point2D& p : s.pts){
         left = min(left, p.x); right = max(right, p.x);
         bottom = min(bottom, p.y); top = max(top, p.y);
      }
      if (left < -view_x) s.velocity.x = fabs(s.velocity.x);
      if (right > view_x) s.velocity.x = -fabs(s.velocity.x);
      if (bottom < -view_y) s.velocity.y = fabs(s.velocity.y);
      if (top > view_y) s.velocity.y = -fabs(s.velocity.y);
   }
}

//------------------------------------------------------------------------------------------- overlay
// Thick lines and dots for the selection outlines and the motion indicator, drawn as triangles
// (core profile OpenGL only promises 1 pixel wide GL_LINES)
vector<float> overlay;

void addTri(Point2D a, Point2D b, Point2D c, const float* col){
   for (Point2D p : {a, b, c}){
      float v[7] = {p.x, p.y, col[0], col[1], col[2], 0, 0};
      overlay.insert(overlay.end(), v, v + 7);
   }
}

void addLine(Point2D a, Point2D b, float width, const float* col){
   Dir2D d = b - a;
   float len = d.magnitude();
   if (len < 1e-6f) return;
   Dir2D n(-d.y/len*width/2, d.x/len*width/2);
   addTri(a + n, b + n, b - n, col);
   addTri(a + n, b - n, a - n, col);
}

void addDot(Point2D c, float r, const float* col){
   const int segs = 20;
   for (int i = 0; i < segs; i++){
      float t0 = 2*M_PI*i/segs, t1 = 2*M_PI*(i+1)/segs;
      addTri(c, c + Dir2D(r*cos(t0), r*sin(t0)), c + Dir2D(r*cos(t1), r*sin(t1)), col);
   }
}

void addDashed(Point2D a, Point2D b, float width, const float* col){
   Dir2D d = b - a;
   int dashes = max(1, (int)(d.magnitude()/0.04f));
   for (int i = 0; i < dashes; i += 2){
      float t0 = i/(float)dashes, t1 = min(1.f, (i+1)/(float)dashes);
      addLine(a + Dir2D(d.x*t0, d.y*t0), a + Dir2D(d.x*t1, d.y*t1), width, col);
   }
}

void addArrow(Point2D a, Point2D b, float width, const float* col){
   addLine(a, b, width, col);
   Dir2D d = b - a;
   float len = d.magnitude();
   if (len < 0.03f) return;
   Dir2D u(d.x/len, d.y/len), n(-u.y, u.x);
   float head = 0.035f;
   addTri(b + Dir2D(u.x*head*0.4f, u.y*head*0.4f), b - Dir2D(u.x*head, u.y*head) + Dir2D(n.x*head*0.6f, n.y*head*0.6f),
          b - Dir2D(u.x*head, u.y*head) - Dir2D(n.x*head*0.6f, n.y*head*0.6f), col);
}

void addOutline(const vector<Point2D>& pts, float width, const float* col, bool dashed = false){
   for (size_t i = 0; i < pts.size(); i++){
      if (dashed) addDashed(pts[i], pts[(i+1)%pts.size()], width, col);
      else addLine(pts[i], pts[(i+1)%pts.size()], width, col);
   }
}

const float WHITE[3] = {0.97f, 0.97f, 0.97f};
const float YELLOW[3] = {1.0f, 0.78f, 0.12f};
const float GHOST[3] = {0.25f, 0.33f, 0.45f};
const float BLUE[3] = {0.16f, 0.55f, 0.95f};

void buildOverlay(bool dragging){
   overlay.clear();

   // Selected shapes get an outline and corner handles
   for (Shape& s : shapes){
      if (!s.selected) continue;
      addOutline(s.pts, 0.007f, WHITE);
      for (Point2D& p : s.pts) addDot(p, 0.012f, WHITE);
   }

   if (!dragging){
      // Hovering: show what a click would grab
      Grab grab; int part;
      int hit = pickShape(hover_mouse, grab, part);
      if (hit < 0) return;
      Shape& s = shapes[hit];
      if (grab == SCALE) addDot(s.pts[part], 0.022f, YELLOW);
      if (grab == ROTATE) addLine(s.pts[part], s.pts[(part+1)%s.pts.size()], 0.014f, YELLOW);
      if (grab == TRANSLATE) addOutline(s.pts, 0.009f, YELLOW);
      return;
   }
   if (active < 0) return;

   // Dragging: a dashed ghost of every selected shape where it started, plus a sign for the motion
   for (Shape& s : shapes){
      if (!s.selected) continue;
      Shape ghost = s;
      ghost.pos = s.clicked_pos; ghost.angle = s.clicked_angle; ghost.scale = s.clicked_size;
      updateGeometry(ghost);
      addOutline(ghost.pts, 0.006f, GHOST, true);
   }
   Shape& a = shapes[active];
   if (do_translate){
      addArrow(a.clicked_pos, a.pos, 0.01f, YELLOW);
      float r = 0.07f;  // four way arrow at the center
      for (Dir2D d : {Dir2D(r,0), Dir2D(-r,0), Dir2D(0,r), Dir2D(0,-r)}) addArrow(a.pos, a.pos + d, 0.008f, BLUE);
   }
   if (do_rotate){
      Dir2D init_dir = clicked_mouse - a.clicked_pos;
      float radius = init_dir.magnitude();
      float start = atan2(init_dir.y, init_dir.x);
      float sweep = -(a.angle - a.clicked_angle);
      Point2D end = a.pos + Dir2D(radius*cos(start + sweep), radius*sin(start + sweep));
      addLine(a.pos, a.pos + init_dir, 0.006f, GHOST);
      addLine(a.pos, end, 0.008f, BLUE);
      int segs = max(2, (int)(fabs(sweep)*24));
      Point2D prev = a.pos + init_dir;
      for (int i = 1; i <= segs; i++){
         float t = start + sweep*i/segs;
         Point2D p = a.pos + Dir2D(radius*cos(t), radius*sin(t));
         if (i == segs) addArrow(prev, p, 0.01f, YELLOW);
         else addLine(prev, p, 0.01f, YELLOW);
         prev = p;
      }
      addDot(a.pos, 0.014f, BLUE);
   }
   if (do_scale){
      Point2D corner = a.pts[active_part];
      Dir2D out = corner - a.pos;
      float len = out.magnitude();
      Dir2D u(out.x/len, out.y/len);
      addDashed(a.pos, corner, 0.006f, BLUE);
      addArrow(corner, corner + Dir2D(u.x*0.09f, u.y*0.09f), 0.01f, YELLOW);
      addArrow(corner, corner - Dir2D(u.x*0.09f, u.y*0.09f), 0.01f, YELLOW);
      addDot(a.pos, 0.014f, BLUE);
   }
}

// ----------------------- //
// OpenGL
// ----------------------- //

// Shader sources
const GLchar* vertexSource =
   "#version 150 core\n"
   "in vec2 position; in vec3 inColor; in vec2 inTexcoord;"
   "uniform vec2 viewScale;"  // squeezes the world into the window so shapes keep their proportions
   "out vec3 Color; out vec2 texcoord;"
   "void main() { Color = inColor; gl_Position = vec4(position*viewScale, 0.0, 1.0); texcoord = inTexcoord; }";
const GLchar* fragmentSource =
   "#version 150 core\n"
   "uniform sampler2D tex0; uniform int useTexture; in vec3 Color; in vec2 texcoord; out vec3 outColor;"
   "void main() { outColor = useTexture == 1 ? texture(tex0, texcoord).rgb : Color; }";

void updateViewport(SDL_Window* window){
   SDL_GetWindowSize(window, &screen_width, &screen_height);
   int pw, ph;
   SDL_GetWindowSizeInPixels(window, &pw, &ph);
   glViewport(0, 0, pw, ph);
   float aspect = screen_width/(float)screen_height;
   view_x = aspect >= 1 ? aspect : 1;
   view_y = aspect >= 1 ? 1 : 1/aspect;
}

// Window pixels to world coordinates
Point2D toWorld(float px, float py){
   return Point2D((2*px/(float)screen_width - 1)*view_x, (1 - 2*py/(float)screen_height)*view_y);
}

const float backgrounds[4][3] = {{0.6f,0.6f,0.6f}, {0.13f,0.15f,0.19f}, {0.93f,0.91f,0.86f}, {0.17f,0.38f,0.42f}};

int main(int argc, char *argv[]){

   //Initialize Graphics (for OpenGL)
   if (!SDL_Init(SDL_INIT_VIDEO)) {
      printf("SDL_Init Error: %s\n", SDL_GetError());
      return 1;
   }

   //Ask SDL to get a fairly recent version of OpenGL (3.2 or greater)
   SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
   SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
   SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);

   SDL_Window* window = SDL_CreateWindow("Interactive 2D Geometry (SDL3 + OpenGL 3.2)", screen_width, screen_height,
                                         SDL_WINDOW_OPENGL|SDL_WINDOW_RESIZABLE);
   if (!window) {
      printf("SDL_CreateWindow Error: %s\n", SDL_GetError());
      SDL_Quit();
      return 1;
   }

   // Create an OpenGL context associated with the window (the context is like a "state" for OpenGL)
   SDL_GLContext context = SDL_GL_CreateContext(window);
   if (!context) {
      printf("SDL_GL_CreateContext Error: %s\n", SDL_GetError());
      SDL_DestroyWindow(window);
      SDL_Quit();
      return 1;
   }

   // OpenGL functions are loaded from the driver using glad library
   if (!gladLoadGLLoader((GLADloadproc)SDL_GL_GetProcAddress)){
      printf("ERROR: Failed to initialize OpenGL context.\n");
      return -1;
   }
   printf("OpenGL loaded\n");
   printf("Vendor:   %s\n", glGetString(GL_VENDOR));
   printf("Renderer: %s\n", glGetString(GL_RENDERER));
   printf("Version:  %s\n", glGetString(GL_VERSION));
   updateViewport(window);

   // Compile and link the shaders
   GLuint vertexShader = glCreateShader(GL_VERTEX_SHADER);
   glShaderSource(vertexShader, 1, &vertexSource, NULL);
   glCompileShader(vertexShader);
   GLint status;
   glGetShaderiv(vertexShader, GL_COMPILE_STATUS, &status);
   if (status != GL_TRUE) {
      char buffer[512];
      glGetShaderInfoLog(vertexShader, 512, NULL, buffer);
      printf("Vertex Shader Compile Error: %s\n",buffer);
   }
   GLuint fragmentShader = glCreateShader(GL_FRAGMENT_SHADER);
   glShaderSource(fragmentShader, 1, &fragmentSource, NULL);
   glCompileShader(fragmentShader);
   glGetShaderiv(fragmentShader, GL_COMPILE_STATUS, &status);
   if (status != GL_TRUE) {
      char buffer[512];
      glGetShaderInfoLog(fragmentShader, 512, NULL, buffer);
      printf("Fragment Shader Compile Error: %s\n",buffer);
   }
   GLuint shaderProgram = glCreateProgram();
   glAttachShader(shaderProgram, vertexShader);
   glAttachShader(shaderProgram, fragmentShader);
   glBindFragDataLocation(shaderProgram, 0, "outColor");
   glLinkProgram(shaderProgram);
   glUseProgram(shaderProgram);
   GLint uniViewScale = glGetUniformLocation(shaderProgram, "viewScale");
   GLint uniUseTexture = glGetUniformLocation(shaderProgram, "useTexture");
   glUniform1i(glGetUniformLocation(shaderProgram, "tex0"), 0);
   glActiveTexture(GL_TEXTURE0);

   // One vertex buffer, refilled every frame with the shapes and then the overlay (x,y,r,g,b,u,v)
   GLuint vao;
   glGenVertexArrays(1, &vao);
   glBindVertexArray(vao);
   GLuint vbo; glGenBuffers(1, &vbo);
   glBindBuffer(GL_ARRAY_BUFFER, vbo);
   GLint posAttrib = glGetAttribLocation(shaderProgram, "position");
   glVertexAttribPointer(posAttrib, 2, GL_FLOAT, GL_FALSE, 7*sizeof(float), 0);
   glEnableVertexAttribArray(posAttrib);
   GLint colAttrib = glGetAttribLocation(shaderProgram, "inColor");
   glVertexAttribPointer(colAttrib, 3, GL_FLOAT, GL_FALSE, 7*sizeof(float), (void*)(2*sizeof(float)));
   glEnableVertexAttribArray(colAttrib);
   GLint texAttrib = glGetAttribLocation(shaderProgram, "inTexcoord");
   glVertexAttribPointer(texAttrib, 2, GL_FLOAT, GL_FALSE, 7*sizeof(float), (void*)(5*sizeof(float)));
   glEnableVertexAttribArray(texAttrib);

   shapes.push_back(makeShape(Point2D(0,0), 0));

   bool done = false;
   bool mouse_dragging = false;
   bool fullscreen = false;
   int background = 0;
   Uint64 last = SDL_GetTicksNS();

   while (!done){
      SDL_Event event;
      while (SDL_PollEvent(&event)){
         switch (event.type) {
            case SDL_EVENT_QUIT:
               done = true;
               break;

            case SDL_EVENT_WINDOW_RESIZED:
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
               updateViewport(window);
               break;

            case SDL_EVENT_KEY_DOWN: {
               if (event.key.repeat) break;
               SDL_Keycode key = event.key.key;
               if (key == SDLK_ESCAPE || key == SDLK_Q) done = true;
               if (key == SDLK_F) {
                  fullscreen = !fullscreen;
                  SDL_SetWindowFullscreen(window, fullscreen);
               }
               if (key == SDLK_R) r_keyPressed();
               if (key == SDLK_N) addSquare();
               if (key == SDLK_DELETE || key == SDLK_BACKSPACE) removeSelected();
               if (key == SDLK_A) for (Shape& s : shapes) s.selected = true;
               if (key == SDLK_3 || key == SDLK_4) forTargets([&](Shape& s){ s.triangle = key == SDLK_3; updateGeometry(s); });
               if (key == SDLK_T) forTargets([](Shape& s){ s.texture = (s.texture + 1) % textures.size(); });
               if (key == SDLK_B) {
                  brighten = !brighten;
                  for (Texture& t : textures) if (t.id) uploadTexture(t);
               }
               if (key == SDLK_G) background = (background + 1) % 4;
               if (key == SDLK_SPACE) animating = !animating;
               break;
            }

            case SDL_EVENT_MOUSE_BUTTON_DOWN:
               if (event.button.button == SDL_BUTTON_LEFT) {
                  Point2D m = toWorld(event.button.x, event.button.y);
                  mouseClicked(m.x, m.y, (SDL_GetModState() & SDL_KMOD_SHIFT) != 0);
                  mouse_dragging = active >= 0;
               }
               break;

            case SDL_EVENT_MOUSE_BUTTON_UP:
               if (event.button.button == SDL_BUTTON_LEFT) {
                  mouse_dragging = false;
                  active = -1;
               }
               break;

            case SDL_EVENT_MOUSE_MOTION: {
               hover_mouse = toWorld(event.motion.x, event.motion.y);
               if (mouse_dragging) mouseDragged(hover_mouse.x, hover_mouse.y);
               break;
            }
         }
      }

      Uint64 now = SDL_GetTicksNS();
      float dt = min(0.05f, (now - last)/1e9f);
      last = now;
      if (animating) animate(dt, mouse_dragging);

      // Shapes: each one is a fan of triangles around its first corner, drawn with its own texture
      vector<float> verts;
      vector<int> first, count;
      for (Shape& s : shapes){
         const vector<Corner>& c = s.corners();
         first.push_back(verts.size()/7);
         for (size_t i = 1; i + 1 < c.size(); i++){
            for (size_t k : {(size_t)0, i, i + 1}){
               float v[7] = {s.pts[k].x, s.pts[k].y, 1, 1, 1, c[k].u, c[k].v};
               verts.insert(verts.end(), v, v + 7);
            }
         }
         count.push_back(verts.size()/7 - first.back());
      }
      buildOverlay(mouse_dragging);
      int overlayFirst = verts.size()/7;
      verts.insert(verts.end(), overlay.begin(), overlay.end());
      glBufferData(GL_ARRAY_BUFFER, verts.size()*sizeof(float), verts.data(), GL_DYNAMIC_DRAW);

      const float* bg = backgrounds[background];
      glClearColor(bg[0], bg[1], bg[2], 1.0f);
      glClear(GL_COLOR_BUFFER_BIT);
      glUniform2f(uniViewScale, 1/view_x, 1/view_y);

      glUniform1i(uniUseTexture, 1);
      for (size_t i = 0; i < shapes.size(); i++){
         glBindTexture(GL_TEXTURE_2D, getTexture(shapes[i].texture));
         glDrawArrays(GL_TRIANGLES, first[i], count[i]);
      }
      glUniform1i(uniUseTexture, 0);
      glDrawArrays(GL_TRIANGLES, overlayFirst, overlay.size()/7);

      SDL_GL_SwapWindow(window); // Double buffering
   }

   glDeleteProgram(shaderProgram);
   glDeleteShader(fragmentShader);
   glDeleteShader(vertexShader);
   glDeleteBuffers(1, &vbo);
   glDeleteVertexArrays(1, &vao);
   for (Texture& t : textures) if (t.id) glDeleteTextures(1, &t.id);

   SDL_GL_DestroyContext(context);
   SDL_DestroyWindow(window);
   SDL_Quit();
   return 0;
}
