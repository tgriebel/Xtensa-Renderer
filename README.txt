Materials
+ Picture/video included in the 'Screenshots' folder
+ Launch using "RUNME.bat" in the root

Controls
+ Space starts the game
+ WASD moves the camera over the field
+ Mouse wheel applies a fixed step camera zoom

Implementation

Renderer
   Uses custom renderer, Xtensa.
   Xtensa is Vulkan based. I wrote the entirety of the code over the course of 5 years. It measures about 45k LoC. 25k was completely unassisted by AI. I keep tight itteration loops with AI
   Xtensa features abstractions over the API layer and provides a good set of graphics features
   Chromatic Abberation and bloom feature in this sample.
   
   The renderer was modified with hardcoded minimap support. The high-level rendering was already in place. Claude generated all this code and can be searched by references to "minimap".
   I view this as a hack at a design-level, though the code itself is perfectly fine.
   
   All other rendering support existed prior, is open source, and covered under its original license.
   The source can be found here: https://github.com/tgriebel/Xtensa-Renderer
   
   There isn't much unique art so draws are efficiently batched via DrawInstance calls
   
Assignment Files:
* SnakeScene.h/cpp
* snake.json

Claude-Code:
   * Claude was used heavily to prototype and meet the initial requirements.
   * I focused more on high-level stuff, but I did clean up and rework the output a lot (often using more focused prompts)
   * I'm generally not that satisfied with Claude unless it's boilerplate or extrapolating existing patterns
   * I've cleaned up much of what it generated.
   
   Example prompts
   
		Can you add the entity hash to `view.drawGroup[ passIx ].Add( surf, instance );`
		In that function, create a map between the hash and the instance index
		
		The minimap graphics should use unlit shaders -- Basic.
		They had a bug where they were invisible after alpha changes were made.
		can you make sure the alpha is 1.0 when you switch the material/shader back

   
Design Considerations:

I've decided everything is a particle. The requirements wanted the snake to explode so that seemed fitting.
Additionally, movement is more satisfying when physics involved. Snakes are connected as hookean springs
I've written a particle system 15 years ago and worked with them professionally for years, but Claude did a lot of the work here.
Particles use a simple implicit-euler for integration. Good enough for this game, but needs some care regarding numerical stability on springs

Xtensa decouples rendering and scene logic. Entities are manipulable objects within scenes.
They have limitations regarding materials and models currently so I've decided to live with the 1:1 restrictions between entities and models
Particles are in a giant bucket for cache-effiicency. Similar motivation as ECS, but very limited in scope


Optimizations

+ Scene logic uses a spatial-grid. This is a similar to a lighgrid--prefixed summed binned indices into a linear array.
+ Draws are batched into instances. There's little unique art so this alone eliminates most drawcalls.
+ The interface between the Scene/Renderer wasn't really built for dynamic scenes so I reworked things to have quick surface updates (e.g. transforms). It follows a retained draw model used by idTech and UE