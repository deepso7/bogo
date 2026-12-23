// A few hundred bodies of every simple shape fall on each other. Prints where they end up.
#include <cstdio>
#include "btBulletDynamicsCommon.h"

int main() {
    btDefaultCollisionConfiguration configuration;
    btCollisionDispatcher dispatcher(&configuration);
    btDbvtBroadphase broadphase;
    btSequentialImpulseConstraintSolver solver;
    btDiscreteDynamicsWorld world(&dispatcher, &broadphase, &solver, &configuration);
    btBoxShape floor(btVector3(50, 1, 50));
    btRigidBody ground(btRigidBody::btRigidBodyConstructionInfo(0, nullptr, &floor));
    world.addRigidBody(&ground);
    btConvexHullShape hull;
    for (int i = 0; i < 8; i++) hull.addPoint(btVector3(i & 1 ? 0.6f : -0.5f, i & 2 ? 0.4f : -0.6f, i & 4 ? 0.7f : -0.3f));
    btCollisionShape *shapes[] = { new btBoxShape(btVector3(0.5f, 0.4f, 0.3f)), new btSphereShape(0.5f), new btCapsuleShape(0.3f, 0.6f), new btCylinderShape(btVector3(0.4f, 0.5f, 0.4f)), new btConeShape(0.5f, 1), &hull };
    btAlignedObjectArray<btRigidBody *> bodies;
    for (int i = 0; i < 300; i++) {
        btCollisionShape *shape = shapes[i % 6];
        btVector3 inertia;
        shape->calculateLocalInertia(1, inertia);
        btTransform at(btQuaternion(btVector3(1, 2, 3).normalized(), i * 0.37f), btVector3(i % 7 * 0.9f, 3 + i * 0.4f, i % 5 * 0.8f));
        bodies.push_back(new btRigidBody(btRigidBody::btRigidBodyConstructionInfo(1, new btDefaultMotionState(at), shape, inertia)));
        world.addRigidBody(bodies[i]);
    }
    for (int i = 0; i < 400; i++) world.stepSimulation(1 / 60.0f, 0);
    for (int i = 0; i < bodies.size(); i++) {
        const btVector3 &p = bodies[i]->getWorldTransform().getOrigin();
        printf("%d %a %a %a\n", i, p.x(), p.y(), p.z());
    }
}
