Controls
+ Space starts the game
+ WASD moves the camera over the field
+ Mouse wheel applies a fixed step camera zoom

Implementation

Renderer
   Uses custom renderer, Xtensa.
   Xtensa is Vulkan based. I wrote the entirety of the code over the course of 5 years. It measures about 45k LoC
   Xtensa features abstractions over the API layer and provides a good set of graphics features
   Chromatic Abberation, refraction, and bloom feature heavily in this sample.
   
   The renderer was modified with hardcoded minimap support. The high-level rendering was already in place. Claude generated all this code and can be searched by references to "minimap".
   I view this as a hack at a design-level, though the code is perfectly fine.
   
   All other rendering support existed prior, is open source, and covered under its original license.
   The source can be found here: https://github.com/tgriebel/Xtensa-Renderer
   
   There isn't much unique art so draws are efficiently batched via DrawInstance calls
   
Assignment Files:
+ SnakeScene.h/cpp
+ snake.json

Claude-Code:
   Claude was used heavily to prototype and meet the initial requirements.
   I'm generally not that satisfied with Claude unless it's boilerplate or extrapolating existing patterns
   I've cleaned up much of what it generated.
   
   Example prompts
   
   
Design Considerations:

I've decided that everything is a particle. The requirements wanted the snake to explode so that seemed fitting.
Additionally movement is more satisfying when there is physics involved. Snakes are connected as hookean springs
Particles use a simple implicit-euler for integration. Good enough for this game.

Xtensa decouples rendering and scene logic. Entities are manipulable objects within scenes.
They have limitations regarding materials and models currently so I've decided to live with the 1:1 restrictions between entities and models
Particles are in a giant bucket for cache-effiicency. Similar motivation as ECS, but very limited in scope


Optimizations

+ Scene logic uses a spatial-grid. This is a similar to a lighgrid in some sense--prefixed summed binned that index into a linear array.
+ Draws are batched into instances. There's little unique art so this alone eliminates most drawcalls.