// Geometry-shader programs on Metal by transform feedback (included by
// mesa_metal_dispatch.c after mesa_metal_resident.inc).
//
// Metal has no geometry stage. For a program with vertex, geometry and
// fragment shaders, Mesa runs the vertex and geometry stages only -- with
// GL_RASTERIZER_DISCARD and transform feedback capturing every emitted
// vertex -- so the draw touches no framebuffer and needs no resident sync.
// The captured primitives are then drawn through the normal bridge path with a
// generated pass-through vertex shader and the program's own fragment shader.
// Anything this cannot express exactly (clip distances in use, arrays or
// matrices among the geometry outputs, too many outputs, image units, active
// application transform feedback) keeps the whole draw on Mesa as before.
// LR_MESA_METAL_GEOMETRY=off disables the path.

#define GS_SHADOWS 256
#define GS_VARYINGS 8   /* gl_Position + 7: the bridge's LR_GL_MAX_ATTRIBUTES */
struct gs_varying {char name[128],lvalue[160];GLenum type,base;unsigned components,offset;int integer;};
struct gs_shadow {
 uintptr_t group;GLuint program,tf,synth,vao,buffer,query,feedback;size_t buffer_bytes;
 GLenum tf_mode;GLint max_vertices;unsigned count,stride;int clip,failed;
 struct gs_varying v[GS_VARYINGS];
};
static struct gs_shadow gs_shadows[GS_SHADOWS];
static pthread_mutex_t gs_lock=PTHREAD_MUTEX_INITIALIZER;
static _Atomic uint64_t stats_gs_draws,stats_gs_fallbacks,stats_gs_dropped;

static int gs_disabled(void){const char *v=config("LR_MESA_METAL_GEOMETRY");return v&&!strcmp(v,"off");}

static struct gs_shadow *gs_find(uintptr_t group,GLuint program){
 for(unsigned i=0;i<GS_SHADOWS;i++)if(gs_shadows[i].program==program&&gs_shadows[i].group==group)return &gs_shadows[i];
 return NULL;
}
static void gs_forget(uintptr_t group,GLuint program){
 pthread_mutex_lock(&gs_lock);struct gs_shadow *s=gs_find(group,program);
 if(s){if(s->tf)glDeleteProgram(s->tf);if(s->synth)glDeleteProgram(s->synth);if(s->vao)glDeleteVertexArrays(1,&s->vao);if(s->buffer)glDeleteBuffers(1,&s->buffer);if(s->query)glDeleteQueries(1,&s->query);if(s->feedback)glDeleteTransformFeedbacks(1,&s->feedback);memset(s,0,sizeof *s);}
 pthread_mutex_unlock(&gs_lock);
}

static int gs_type_info(GLenum type,GLenum *base,unsigned *components,int *integer){
 switch(type){
  case GL_FLOAT:*base=GL_FLOAT;*components=1;*integer=0;return 1;
  case GL_FLOAT_VEC2:*base=GL_FLOAT;*components=2;*integer=0;return 1;
  case GL_FLOAT_VEC3:*base=GL_FLOAT;*components=3;*integer=0;return 1;
  case GL_FLOAT_VEC4:*base=GL_FLOAT;*components=4;*integer=0;return 1;
  case GL_INT:*base=GL_INT;*components=1;*integer=1;return 1;
  case GL_INT_VEC2:*base=GL_INT;*components=2;*integer=1;return 1;
  case GL_INT_VEC3:*base=GL_INT;*components=3;*integer=1;return 1;
  case GL_INT_VEC4:*base=GL_INT;*components=4;*integer=1;return 1;
  case GL_UNSIGNED_INT:*base=GL_UNSIGNED_INT;*components=1;*integer=1;return 1;
  case GL_UNSIGNED_INT_VEC2:*base=GL_UNSIGNED_INT;*components=2;*integer=1;return 1;
  case GL_UNSIGNED_INT_VEC3:*base=GL_UNSIGNED_INT;*components=3;*integer=1;return 1;
  case GL_UNSIGNED_INT_VEC4:*base=GL_UNSIGNED_INT;*components=4;*integer=1;return 1;
 }
 return 0;
}
static const char *gs_glsl_type(GLenum type){
 switch(type){case GL_FLOAT:return "float";case GL_FLOAT_VEC2:return "vec2";case GL_FLOAT_VEC3:return "vec3";case GL_FLOAT_VEC4:return "vec4";
  case GL_INT:return "int";case GL_INT_VEC2:return "ivec2";case GL_INT_VEC3:return "ivec3";case GL_INT_VEC4:return "ivec4";
  case GL_UNSIGNED_INT:return "uint";case GL_UNSIGNED_INT_VEC2:return "uvec2";case GL_UNSIGNED_INT_VEC3:return "uvec3";case GL_UNSIGNED_INT_VEC4:return "uvec4";}
 return NULL;
}

// Is `word` at s[i] a whole identifier?
static int gs_word_at(const char *src,size_t i,const char *word){
 size_t n=strlen(word);if(strncmp(src+i,word,n))return 0;
 if(i>0&&(isalnum((unsigned char)src[i-1])||src[i-1]=='_'))return 0;
 return !(isalnum((unsigned char)src[i+n])||src[i+n]=='_');
}
// Start of the declaration containing position i: after the previous ';', '}'
// or preprocessor line, so leading qualifiers (flat, noperspective, layout) stay.
static size_t gs_decl_start(const char *src,size_t i){
 while(i>0&&src[i-1]!=';'&&src[i-1]!='}'&&src[i-1]!='{'){if(src[i-1]=='\n'&&i>1){size_t l=i-1;while(l>0&&src[l-1]!='\n')l--;const char *p=src+l;while(*p==' '||*p=='\t')p++;if(*p=='#')break;}i--;}
 return i;
}
// The geometry shader's top-level declaration of output block `block`
// ("out block { ... } instance;"): copied verbatim, instance name returned.
static int gs_block_decl(const char *src,const char *block,char *out,size_t out_size,char *instance,size_t instance_size){
 for(size_t i=0;src[i];i++){
  if(!gs_word_at(src,i,"out"))continue;size_t j=i+3;while(isspace((unsigned char)src[j]))j++;
  if(!gs_word_at(src,j,block))continue;j+=strlen(block);while(isspace((unsigned char)src[j]))j++;if(src[j]!='{')continue;
  size_t close=j;int depth=0;for(;src[close];close++){if(src[close]=='{')depth++;else if(src[close]=='}'&&--depth==0)break;}if(!src[close])return 0;
  size_t end=close+1;while(src[end]&&src[end]!=';')end++;if(!src[end])return 0;
  size_t k=close+1;while(isspace((unsigned char)src[k]))k++;size_t n=0;while(k<end&&(isalnum((unsigned char)src[k])||src[k]=='_')&&n+1<instance_size)instance[n++]=src[k++];instance[n]=0;
  size_t start=gs_decl_start(src,i);if(end+1-start+1>out_size)return 0;memcpy(out,src+start,end+1-start);out[end+1-start]=0;return 1;
 }
 return 0;
}
// "...out <type> name;" at top level (qualifiers before it kept).
static int gs_var_decl(const char *src,const char *name,char *out,size_t out_size){
 for(size_t i=0;src[i];i++){
  if(!gs_word_at(src,i,"out"))continue;size_t j=i+3;while(isspace((unsigned char)src[j]))j++;
  while(isalnum((unsigned char)src[j])||src[j]=='_')j++;while(isspace((unsigned char)src[j]))j++;   // type
  if(!gs_word_at(src,j,name))continue;size_t end=j+strlen(name);while(isspace((unsigned char)src[end]))end++;if(src[end]!=';')continue;
  size_t start=gs_decl_start(src,i);if(end+1-start+1>out_size)return 0;memcpy(out,src+start,end+1-start);out[end+1-start]=0;return 1;
 }
 return 0;
}

// The output block declaring member `name` (blocks without an instance name
// expose their members as plain names): its block name, or 0.
static int gs_block_of_member(const char *src,const char *name,char *block,size_t block_size){
 for(size_t i=0;src[i];i++){
  if(!gs_word_at(src,i,"out"))continue;size_t j=i+3;while(isspace((unsigned char)src[j]))j++;
  size_t b=j;while(isalnum((unsigned char)src[j])||src[j]=='_')j++;size_t bn=j-b;while(isspace((unsigned char)src[j]))j++;
  if(src[j]!='{'||!bn||bn>=block_size)continue;
  size_t close=j;while(src[close]&&src[close]!='}')close++;
  for(size_t k=j;k<close;k++)if(gs_word_at(src,k,name)){memcpy(block,src+b,bn);block[bn]=0;return 1;}
 }
 return 0;
}
static char *gs_shader_source(GLuint shader){
 GLint length=0;glGetShaderiv(shader,GL_SHADER_SOURCE_LENGTH,&length);if(length<=1)return NULL;
 char *s=calloc((size_t)length,1);if(s)glGetShaderSource(shader,length,NULL,s);return s;
}
static void gs_copy_attribute_bindings(GLuint from,GLuint to){
 GLint n=0;glGetProgramiv(from,GL_ACTIVE_ATTRIBUTES,&n);
 for(GLint i=0;i<n;i++){char name[256];GLint size;GLenum type;glGetActiveAttrib(from,(GLuint)i,sizeof name,NULL,&size,&type,name);if(!strncmp(name,"gl_",3))continue;GLint location=glGetAttribLocation(from,name);if(location>=0)glBindAttribLocation(to,(GLuint)location,name);}
}

// Build the two shadow programs for a just-linked vertex+geometry+fragment program.
static void gs_build(struct bridge_context *c,GLuint program){
 if(gs_disabled())return;
 GLuint attached[4]={0};GLsizei count=0;glGetAttachedShaders(program,4,&count,attached);if(count!=3)return;
 GLuint vs=0,gs=0,fs=0;for(GLsizei i=0;i<count;i++){GLint type=0;glGetShaderiv(attached[i],GL_SHADER_TYPE,&type);if(type==GL_VERTEX_SHADER)vs=attached[i];else if(type==GL_GEOMETRY_SHADER)gs=attached[i];else if(type==GL_FRAGMENT_SHADER)fs=attached[i];}
 if(!vs||!gs||!fs)return;
 gs_forget(c->group,program);
 typeof(&glLinkProgram) link=original("glLinkProgram");if(!link)return;
 struct gs_shadow s={.group=c->group,.program=program};const char *reason="";char *gs_source=NULL,*vs_text=NULL;
 GLint output=0;glGetProgramiv(program,GL_GEOMETRY_OUTPUT_TYPE,&output);glGetProgramiv(program,GL_GEOMETRY_VERTICES_OUT,&s.max_vertices);
 s.tf_mode=output==GL_TRIANGLE_STRIP?GL_TRIANGLES:output==GL_LINE_STRIP?GL_LINES:output==GL_POINTS?GL_POINTS:0;
 if(!s.tf_mode||s.max_vertices<1||s.max_vertices>1024){reason="output-type";goto failed;}
 // Vertex + geometry stages alone: its outputs are what the geometry stage emits.
 s.tf=glCreateProgram();glAttachShader(s.tf,vs);glAttachShader(s.tf,gs);gs_copy_attribute_bindings(program,s.tf);link(s.tf);
 GLint ok=0;glGetProgramiv(s.tf,GL_LINK_STATUS,&ok);if(!ok){reason="vertex-geometry-link";goto failed;}
 // What to capture: the fragment shader's inputs (a vertex+geometry program
 // without its fragment stage drops every unread output), plus gl_Position.
 // A separable program holding only the fragment shader lists them.
 const char *names[GS_VARYINGS];int position=0;
 snprintf(s.v[0].name,sizeof s.v[0].name,"gl_Position");s.v[0].type=GL_FLOAT_VEC4;gs_type_info(GL_FLOAT_VEC4,&s.v[0].base,&s.v[0].components,&s.v[0].integer);s.count=1;
 {GLuint inputs_program=glCreateProgram();glProgramParameteri(inputs_program,GL_PROGRAM_SEPARABLE,GL_TRUE);glAttachShader(inputs_program,fs);link(inputs_program);glDetachShader(inputs_program,fs);
  glGetProgramiv(inputs_program,GL_LINK_STATUS,&ok);if(!ok){glDeleteProgram(inputs_program);reason="fragment-inputs";goto failed;}
  GLint inputs=0;glGetProgramInterfaceiv(inputs_program,GL_PROGRAM_INPUT,GL_ACTIVE_RESOURCES,&inputs);
  for(GLint i=0;i<inputs;i++){
   char name[128];glGetProgramResourceName(inputs_program,GL_PROGRAM_INPUT,(GLuint)i,sizeof name,NULL,name);
   GLenum props[2]={GL_TYPE,GL_ARRAY_SIZE};GLint values[2]={0,0};glGetProgramResourceiv(inputs_program,GL_PROGRAM_INPUT,(GLuint)i,2,props,2,NULL,values);
   if(!strcmp(name,"gl_FragCoord")||!strcmp(name,"gl_FrontFacing")||!strcmp(name,"gl_PointCoord")||!strcmp(name,"gl_SampleID")||!strcmp(name,"gl_SamplePosition")||!strcmp(name,"gl_HelperInvocation"))continue;
   if(!strncmp(name,"gl_",3)){glDeleteProgram(inputs_program);reason="special-input";goto failed;}   // gl_PrimitiveID, gl_Layer, clip distances...
   if(values[1]>1||strchr(name,'[')){glDeleteProgram(inputs_program);reason="array-input";goto failed;}
   if(s.count>=GS_VARYINGS){glDeleteProgram(inputs_program);reason="too-many-inputs";goto failed;}
   struct gs_varying *v=&s.v[s.count];snprintf(v->name,sizeof v->name,"%s",name);v->type=(GLenum)values[0];
   if(!gs_type_info(v->type,&v->base,&v->components,&v->integer)){glDeleteProgram(inputs_program);reason="input-type";goto failed;}
   s.count++;
  }
  glDeleteProgram(inputs_program);}
 // Clip distances written by the geometry stage: the path is only taken while no GL_CLIP_DISTANCEi is enabled.
 {char *source=gs_shader_source(gs);if(source){s.clip=strstr(source,"gl_ClipDistance")!=NULL||strstr(source,"gl_CullDistance")!=NULL;free(source);}}
 (void)position;
 // Inputs the geometry stage never writes are undefined in GL; Mesa removes
 // them and rejects their feedback names. Drop such names (the pass-through
 // shader then leaves them unwritten too) and relink.
 struct gs_varying unwritten[GS_VARYINGS];unsigned nunwritten=0;
 for(;;){
  s.stride=0;for(unsigned i=0;i<s.count;i++){names[i]=s.v[i].name;s.v[i].offset=s.stride;s.stride+=4*s.v[i].components;}
  glTransformFeedbackVaryings(s.tf,(GLsizei)s.count,names,GL_INTERLEAVED_ATTRIBS);link(s.tf);
  glGetProgramiv(s.tf,GL_LINK_STATUS,&ok);if(ok)break;
  char log[400]={0};glGetProgramInfoLog(s.tf,sizeof log,NULL,log);int dropped=0;
  for(unsigned i=1;i<s.count&&!dropped;i++){char needle[180];snprintf(needle,sizeof needle,"varying %s undeclared",s.v[i].name);
   if(strstr(log,needle)){if(nunwritten<GS_VARYINGS)unwritten[nunwritten++]=s.v[i];for(unsigned k=i;k+1<s.count;k++)s.v[k]=s.v[k+1];s.count--;dropped=1;}}
  if(dropped)continue;
  for(char *q=log;*q;q++)if(*q=='\n')*q=' ';note("geometry_feedback_link program=%u log=%.380s",program,log);reason="feedback-link";goto failed;
 }
 // Pass-through vertex shader: the geometry stage's own output declarations.
 gs_source=gs_shader_source(gs);if(!gs_source){reason="geometry-source";goto failed;}
 const char *version=strstr(gs_source,"#version");char version_line[64]="#version 330 core";
 if(version){size_t n=strcspn(version,"\n");if(n<sizeof version_line){memcpy(version_line,version,n);version_line[n]=0;}}
 size_t cap=65536,len=0;vs_text=malloc(cap);if(!vs_text){reason="allocation";goto failed;}
#define GS_APPEND(...) do{int w_=snprintf(vs_text+len,cap-len,__VA_ARGS__);if(w_<0||(size_t)w_>=cap-len){reason="vertex-source-size";goto failed;}len+=(size_t)w_;}while(0)
 GS_APPEND("%s\n",version_line);
 for(unsigned i=0;i<s.count;i++)GS_APPEND("in %s lr_gs_in%u;\n",gs_glsl_type(s.v[i].type),i);
 char seen_blocks[GS_VARYINGS][128]={{0}};unsigned nblocks=0;
 for(unsigned all=1;all<s.count+nunwritten;all++){
  struct gs_varying *v=all<s.count?&s.v[all]:&unwritten[all-s.count];char decl[4096];const char *dot=strchr(v->name,'.');
  if(dot){char block[128];size_t n=(size_t)(dot-v->name);if(n>=sizeof block){reason="block-name";goto failed;}memcpy(block,v->name,n);block[n]=0;char instance[128]={0};
   int known=0;for(unsigned k=0;k<nblocks;k++)if(!strcmp(seen_blocks[k],block))known=1;
   if(!gs_block_decl(gs_source,block,decl,sizeof decl,instance,sizeof instance)){reason="block-declaration";goto failed;}
   if(!known){GS_APPEND("%s\n",decl);snprintf(seen_blocks[nblocks++],sizeof seen_blocks[0],"%s",block);}
   if(instance[0])snprintf(v->lvalue,sizeof v->lvalue,"%s.%s",instance,dot+1);else snprintf(v->lvalue,sizeof v->lvalue,"%s",dot+1);}
  else if(gs_var_decl(gs_source,v->name,decl,sizeof decl)){GS_APPEND("%s\n",decl);snprintf(v->lvalue,sizeof v->lvalue,"%s",v->name);}
  else{char block[128],instance[128]={0};
   if(!gs_block_of_member(gs_source,v->name,block,sizeof block)||!gs_block_decl(gs_source,block,decl,sizeof decl,instance,sizeof instance)){note("geometry_declaration_missing program=%u name=%s",program,v->name);reason="variable-declaration";goto failed;}
   int known=0;for(unsigned k=0;k<nblocks;k++)if(!strcmp(seen_blocks[k],block))known=1;
   if(!known){GS_APPEND("%s\n",decl);snprintf(seen_blocks[nblocks++],sizeof seen_blocks[0],"%s",block);}
   if(instance[0])snprintf(v->lvalue,sizeof v->lvalue,"%s.%s",instance,v->name);else snprintf(v->lvalue,sizeof v->lvalue,"%s",v->name);}
 }
 GS_APPEND("void main(){gl_Position=lr_gs_in0;\n");
 for(unsigned i=1;i<s.count;i++)GS_APPEND(" %s=lr_gs_in%u;\n",s.v[i].lvalue,i);
 GS_APPEND("}\n");
#undef GS_APPEND
 GLuint pass=glCreateShader(GL_VERTEX_SHADER);const char *text=vs_text;glShaderSource(pass,1,&text,NULL);glCompileShader(pass);
 glGetShaderiv(pass,GL_COMPILE_STATUS,&ok);if(!ok){char log[512]={0};glGetShaderInfoLog(pass,sizeof log,NULL,log);note("geometry_pass_through_compile program=%u log=%.400s",program,log);glDeleteShader(pass);reason="pass-through-compile";goto failed;}
 s.synth=glCreateProgram();glAttachShader(s.synth,pass);glAttachShader(s.synth,fs);
 for(unsigned i=0;i<s.count;i++){char name[32];snprintf(name,sizeof name,"lr_gs_in%u",i);glBindAttribLocation(s.synth,i,name);}
 // Fragment outputs keep the application's locations.
 {GLint fo=0;glGetProgramInterfaceiv(program,GL_PROGRAM_OUTPUT,GL_ACTIVE_RESOURCES,&fo);for(GLint i=0;i<fo;i++){char name[128];glGetProgramResourceName(program,GL_PROGRAM_OUTPUT,(GLuint)i,sizeof name,NULL,name);if(!strncmp(name,"gl_",3))continue;GLint location=glGetFragDataLocation(program,name),index=glGetFragDataIndex(program,name);if(location>=0)glBindFragDataLocationIndexed(s.synth,(GLuint)location,(GLuint)(index>0?index:0),name);}}
 link(s.synth);
 glGetProgramiv(s.synth,GL_LINK_STATUS,&ok);if(!ok){char log[512]={0};glGetProgramInfoLog(s.synth,sizeof log,NULL,log);note("geometry_pass_through_link program=%u log=%.400s",program,log);if(config("LR_MESA_METAL_TRACE")){char path[64];snprintf(path,sizeof path,"/tmp/lr-geometry-%u.vert",program);FILE *f=fopen(path,"w");if(f){fputs(vs_text,f);fclose(f);}note("geometry_pass_through_source program=%u path=%s",program,path);}glDetachShader(s.synth,pass);glDeleteShader(pass);reason="pass-through-link";goto failed;}
 int captured=capture_program_sources(c,s.synth);glDetachShader(s.synth,pass);glDeleteShader(pass);   // capture reads the attached sources
 if(!captured){reason="pass-through-capture";goto failed;}
 glGenVertexArrays(1,&s.vao);glGenBuffers(1,&s.buffer);glGenQueries(1,&s.query);glGenTransformFeedbacks(1,&s.feedback);
 free(gs_source);free(vs_text);
 pthread_mutex_lock(&gs_lock);struct gs_shadow *slot=NULL;for(unsigned i=0;i<GS_SHADOWS&&!slot;i++)if(!gs_shadows[i].program)slot=&gs_shadows[i];
 if(slot)*slot=s;pthread_mutex_unlock(&gs_lock);
 if(!slot){glDeleteProgram(s.tf);glDeleteProgram(s.synth);note("geometry_shadow_table_full program=%u",program);return;}
 note("geometry_shadow program=%u outputs=%u stride=%u max_vertices=%d mode=%x clip=%d",program,s.count,s.stride,s.max_vertices,s.tf_mode,s.clip);
 return;
failed:
 note("geometry_shadow_refused program=%u reason=%s",program,reason);
 if(config("LR_MESA_METAL_TRACE")&&gs){char *text=gs_shader_source(gs);char path[64];snprintf(path,sizeof path,"/tmp/lr-geometry-%u.geom",program);FILE *f=text?fopen(path,"w"):NULL;if(f){fputs(text,f);fclose(f);}free(text);}
 if(s.tf)glDeleteProgram(s.tf);if(s.synth)glDeleteProgram(s.synth);free(gs_source);free(vs_text);
}

// Default-block uniforms, block and storage bindings of `from` into `to` (by name).
static int gs_copy_uniforms(GLuint from,GLuint to){
 GLint n=0;glGetProgramiv(to,GL_ACTIVE_UNIFORMS,&n);
 for(GLint i=0;i<n;i++){
  char name[256];GLint size=0;GLenum type=0;glGetActiveUniform(to,(GLuint)i,sizeof name,NULL,&size,&type,name);
  GLint block=-1;GLuint index=(GLuint)i;glGetActiveUniformsiv(to,1,&index,GL_UNIFORM_BLOCK_INDEX,&block);if(block>=0)continue;
  char *bracket=strchr(name,'[');if(bracket)*bracket=0;
  for(GLint k=0;k<size;k++){
   char element[300];if(size>1)snprintf(element,sizeof element,"%s[%d]",name,k);else snprintf(element,sizeof element,"%s",name);
   GLint lt=glGetUniformLocation(to,element),lf=glGetUniformLocation(from,element);if(lt<0)continue;if(lf<0)return 0;
   union{GLfloat f[16];GLint i[16];GLuint u[16];}v;
   switch(type){
    case GL_FLOAT:glGetUniformfv(from,lf,v.f);glProgramUniform1fv(to,lt,1,v.f);break;
    case GL_FLOAT_VEC2:glGetUniformfv(from,lf,v.f);glProgramUniform2fv(to,lt,1,v.f);break;
    case GL_FLOAT_VEC3:glGetUniformfv(from,lf,v.f);glProgramUniform3fv(to,lt,1,v.f);break;
    case GL_FLOAT_VEC4:glGetUniformfv(from,lf,v.f);glProgramUniform4fv(to,lt,1,v.f);break;
    case GL_FLOAT_MAT2:glGetUniformfv(from,lf,v.f);glProgramUniformMatrix2fv(to,lt,1,GL_FALSE,v.f);break;
    case GL_FLOAT_MAT3:glGetUniformfv(from,lf,v.f);glProgramUniformMatrix3fv(to,lt,1,GL_FALSE,v.f);break;
    case GL_FLOAT_MAT4:glGetUniformfv(from,lf,v.f);glProgramUniformMatrix4fv(to,lt,1,GL_FALSE,v.f);break;
    case GL_INT:case GL_BOOL:glGetUniformiv(from,lf,v.i);glProgramUniform1iv(to,lt,1,v.i);break;
    case GL_INT_VEC2:case GL_BOOL_VEC2:glGetUniformiv(from,lf,v.i);glProgramUniform2iv(to,lt,1,v.i);break;
    case GL_INT_VEC3:case GL_BOOL_VEC3:glGetUniformiv(from,lf,v.i);glProgramUniform3iv(to,lt,1,v.i);break;
    case GL_INT_VEC4:case GL_BOOL_VEC4:glGetUniformiv(from,lf,v.i);glProgramUniform4iv(to,lt,1,v.i);break;
    case GL_UNSIGNED_INT:glGetUniformuiv(from,lf,v.u);glProgramUniform1uiv(to,lt,1,v.u);break;
    case GL_UNSIGNED_INT_VEC2:glGetUniformuiv(from,lf,v.u);glProgramUniform2uiv(to,lt,1,v.u);break;
    case GL_UNSIGNED_INT_VEC3:glGetUniformuiv(from,lf,v.u);glProgramUniform3uiv(to,lt,1,v.u);break;
    case GL_UNSIGNED_INT_VEC4:glGetUniformuiv(from,lf,v.u);glProgramUniform4uiv(to,lt,1,v.u);break;
    default:
     if(sampler_2d_type(type)||type==GL_SAMPLER_BUFFER||type==GL_INT_SAMPLER_BUFFER||type==GL_UNSIGNED_INT_SAMPLER_BUFFER||type==GL_SAMPLER_3D||type==GL_SAMPLER_CUBE||type==GL_SAMPLER_2D_ARRAY){glGetUniformiv(from,lf,v.i);glProgramUniform1iv(to,lt,1,v.i);break;}
     return 0;   // a type this copy does not know: keep the draw on Mesa
   }
  }
 }
 GLint blocks=0;glGetProgramiv(to,GL_ACTIVE_UNIFORM_BLOCKS,&blocks);
 for(GLint i=0;i<blocks;i++){char name[256];glGetActiveUniformBlockName(to,(GLuint)i,sizeof name,NULL,name);GLuint f=glGetUniformBlockIndex(from,name);if(f==GL_INVALID_INDEX)return 0;GLint binding=0;glGetActiveUniformBlockiv(from,f,GL_UNIFORM_BLOCK_BINDING,&binding);glUniformBlockBinding(to,(GLuint)i,(GLuint)binding);}
 GLint storages=0;glGetProgramInterfaceiv(to,GL_SHADER_STORAGE_BLOCK,GL_ACTIVE_RESOURCES,&storages);
 for(GLint i=0;i<storages;i++){char name[256];glGetProgramResourceName(to,GL_SHADER_STORAGE_BLOCK,(GLuint)i,sizeof name,NULL,name);GLuint f=glGetProgramResourceIndex(from,GL_SHADER_STORAGE_BLOCK,name);if(f==GL_INVALID_INDEX)return 0;GLenum prop=GL_BUFFER_BINDING;GLint binding=0;glGetProgramResourceiv(from,GL_SHADER_STORAGE_BLOCK,f,1,&prop,1,NULL,&binding);glShaderStorageBlockBinding(to,(GLuint)i,(GLuint)binding);}
 return 1;
}

static LR_TLS int gs_unsynced;
// Mesa draw without resident synchronisation: only for the rasterizer-discard
// capture pass, which reads no framebuffer and writes none.
static void mesa_draw_unsynced(const struct draw_call *d){gs_unsynced=1;mesa_draw(d);gs_unsynced=0;}
static void dispatch_draw(const struct draw_call *draw);
static LR_TLS int gs_active;

// After the draw failed on Metal: 1 when it was drawn here (Metal, or Mesa for
// the captured primitives), 0 to leave the original draw to Mesa.
static int geometry_draw(struct bridge_context *c,const struct draw_call *d){
 if(gs_active||gs_disabled()||!c||!resident_enabled())return 0;
 GLint program=0;glGetIntegerv(GL_CURRENT_PROGRAM,&program);if(!program)return 0;
 pthread_mutex_lock(&gs_lock);struct gs_shadow *found=gs_find(c->group,(GLuint)program);struct gs_shadow s;if(found)s=*found;pthread_mutex_unlock(&gs_lock);
 if(!found||s.failed){if(!found){GLint attached=0;glGetProgramiv((GLuint)program,GL_ATTACHED_SHADERS,&attached);if(attached==3)report_reasonf("gs:no-shadow-%d",program);}return 0;}
 if(glIsEnabled(GL_RASTERIZER_DISCARD)){report_reasonf("gs:discard");return 0;}
 GLboolean active=GL_FALSE;glGetBooleanv(GL_TRANSFORM_FEEDBACK_ACTIVE,&active);if(active){report_reasonf("gs:app-feedback");return 0;}
 if(s.clip)for(int i=0;i<8;i++)if(glIsEnabled(GL_CLIP_DISTANCE0+i)){report_reasonf("gs:clip-enabled");return 0;}
 if(d->kind==8||d->kind==9||d->indirect){report_reasonf("gs:indirect");return 0;}   // indirect draws: Mesa
 GLsizei instances=d->instances>0?d->instances:1;
 uint64_t inputs=(uint64_t)(d->count>0?d->count:0)*(uint64_t)instances;
 uint64_t per=s.tf_mode==GL_TRIANGLES?3u*(uint64_t)s.max_vertices:s.tf_mode==GL_LINES?2u*(uint64_t)s.max_vertices:(uint64_t)s.max_vertices;
 uint64_t bytes=inputs*per*s.stride;if(!bytes)return 1;if(bytes>(64u<<20)){report_reasonf("gs:capture-size");return 0;}
 struct sampler_cache sc;if(!program_samplers(c,s.tf,&sc)||sc.images){report_reasonf("gs:samplers");return 0;}
 gs_active=1;
 GLint saved_feedback=0,saved_tf_buffer=0,saved_vao=0,saved_array=0;
 glGetIntegerv(GL_TRANSFORM_FEEDBACK_BINDING,&saved_feedback);glGetIntegerv(GL_TRANSFORM_FEEDBACK_BUFFER_BINDING,&saved_tf_buffer);
 glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&saved_vao);glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&saved_array);
 int drawn=0;GLuint primitives=0;
 uint64_t gs_t0=atomic_load_explicit(&report_phases,memory_order_relaxed)?report_now():0;
 if(!gs_copy_uniforms((GLuint)program,s.tf)){report_reasonf("gs:uniform-copy");goto restore;}
 if(gs_t0){report_add(REPORT_GS_UNIFORMS,gs_t0,0);gs_t0=report_now();}
 // Textures the vertex/geometry stages sample must be current in Mesa.
 {GLint prior=0;glGetIntegerv(GL_ACTIVE_TEXTURE,&prior);for(unsigned i=0;i<sc.count;i++){GLint unit=-1,texture=0;glGetUniformiv(s.tf,sc.location[i],&unit);if(unit<0)continue;glActiveTexture(GL_TEXTURE0+(GLenum)unit);glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture);if(texture)resident_sync(c,(GLuint)texture,1);}glActiveTexture((GLenum)prior);}
 if(s.buffer_bytes<bytes){glBindBuffer(GL_TRANSFORM_FEEDBACK_BUFFER,s.buffer);glBufferData(GL_TRANSFORM_FEEDBACK_BUFFER,(GLsizeiptr)bytes,NULL,GL_STREAM_COPY);
  pthread_mutex_lock(&gs_lock);found=gs_find(c->group,(GLuint)program);if(found)found->buffer_bytes=bytes;pthread_mutex_unlock(&gs_lock);}
 glBindTransformFeedback(GL_TRANSFORM_FEEDBACK,s.feedback);glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER,0,s.buffer);
 glUseProgram(s.tf);glEnable(GL_RASTERIZER_DISCARD);
 glBeginQuery(GL_TRANSFORM_FEEDBACK_PRIMITIVES_WRITTEN,s.query);glBeginTransformFeedback(s.tf_mode);
 mesa_draw_unsynced(d);
 glEndTransformFeedback();glEndQuery(GL_TRANSFORM_FEEDBACK_PRIMITIVES_WRITTEN);glDisable(GL_RASTERIZER_DISCARD);
 glGetQueryObjectuiv(s.query,GL_QUERY_RESULT,&primitives);
 if(gs_t0){report_add(REPORT_GS_CAPTURE,gs_t0,(uint64_t)primitives);gs_t0=report_now();}
 glBindTransformFeedback(GL_TRANSFORM_FEEDBACK,(GLuint)saved_feedback);
 if(!primitives){drawn=1;goto restore;}   // the geometry stage emitted nothing: GL draws nothing
 // Primitives with a non-finite float output (degenerate input: normalize of a
 // zero vector) have undefined results in GL and are clipped away in practice;
 // the Metal path refuses non-finite attributes, so they are dropped here.
 unsigned per_primitive=s.tf_mode==GL_TRIANGLES?3:s.tf_mode==GL_LINES?2:1;
 glBindBuffer(GL_ARRAY_BUFFER,s.buffer);
 {size_t primitive_bytes=(size_t)per_primitive*s.stride;unsigned char *data=glMapBufferRange(GL_ARRAY_BUFFER,0,(GLsizeiptr)(primitive_bytes*primitives),GL_MAP_READ_BIT|GL_MAP_WRITE_BIT);
  if(!data){report_reasonf("gs:map");goto restore;}
  GLuint kept=0;
  for(GLuint pr=0;pr<primitives;pr++){unsigned char *src=data+(size_t)pr*primitive_bytes;int finite=1;
   for(unsigned vtx=0;vtx<per_primitive&&finite;vtx++)for(unsigned i=0;i<s.count&&finite;i++){if(s.v[i].integer)continue;const float *f=(const float *)(src+(size_t)vtx*s.stride+s.v[i].offset);for(unsigned k=0;k<s.v[i].components;k++)if(!isfinite(f[k]))finite=0;}
   if(!finite)continue;if(kept!=pr)memmove(data+(size_t)kept*primitive_bytes,src,primitive_bytes);kept++;}
  glUnmapBuffer(GL_ARRAY_BUFFER);
  if(kept!=primitives){atomic_fetch_add(&stats_gs_dropped,primitives-kept);report_reasonf("gs:dropped-nonfinite");}
  primitives=kept;}
 if(!primitives){drawn=1;goto restore;}
 // The captured primitives through the bridge, with the program's fragment shader.
 glBindVertexArray(s.vao);glBindBuffer(GL_ARRAY_BUFFER,s.buffer);
 for(unsigned i=0;i<s.count;i++){const void *offset=(const void *)(uintptr_t)s.v[i].offset;
  if(s.v[i].integer)glVertexAttribIPointer(i,(GLint)s.v[i].components,s.v[i].base,(GLsizei)s.stride,offset);else glVertexAttribPointer(i,(GLint)s.v[i].components,GL_FLOAT,GL_FALSE,(GLsizei)s.stride,offset);
  glEnableVertexAttribArray(i);}
 glUseProgram(s.synth);
 if(!gs_copy_uniforms((GLuint)program,s.synth)){report_reasonf("gs:uniform-copy");glBindVertexArray((GLuint)saved_vao);goto restore;}
 {struct draw_call call={.mode=s.tf_mode,.first=0,.count=(GLsizei)(primitives*per_primitive),.instances=1,.kind=0};
  dispatch_draw(&call);}
 if(gs_t0)report_add(REPORT_GS_DRAW,gs_t0,0);
 glBindVertexArray((GLuint)saved_vao);drawn=1;atomic_fetch_add(&stats_gs_draws,1);
restore:
 glUseProgram((GLuint)program);glBindBuffer(GL_ARRAY_BUFFER,(GLuint)saved_array);glBindBuffer(GL_TRANSFORM_FEEDBACK_BUFFER,(GLuint)saved_tf_buffer);
 gs_active=0;
 if(!drawn)atomic_fetch_add(&stats_gs_fallbacks,1);
 return drawn;
}
