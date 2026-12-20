/* The versus screen's face (mu_face_mesh.c): its points, eyes and mouth follow the stick. */
#ifndef MU_FACE_MESH_H
#define MU_FACE_MESH_H
#include <sysdolphin/baselib/forward.h>
/* The fighter's real head, where Melee's own head part (`head`) is not it: the joint its eyes are on, or its highest part. */
HSD_JObj* mu_face_mesh_head(HSD_GObj* gobj, HSD_JObj* head);
int mu_face_mesh_start(HSD_GObj* gobj, HSD_JObj* head);   /* 1: the head's mesh was found and copied */
void mu_face_mesh_frame(float x, float y, float cx, float cy);
#endif
