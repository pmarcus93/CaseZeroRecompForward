# The frame where the world first appears

A loading screen ends in one frame that draws the scene behind it for the first time, and nearly
every texture in it is new to the renderer. It happens twice on the way into play: the main menu's
scene (about 775 textures, 55 MB) and the world (about 705, 41 MB). On an M4 Pro at 30 fps and 720p
the screen stood still for 67 ms at the menu and 58 at the world, in every run, instead of 33.

`CZ_VK_FRAME_TRACE`'s `texUploads` column finds both. The largest one is the MENU, not the world;
the first version of this page took it for the world.

## It was not the decoding

The frame trace books 43 ms to decoding at the menu, and the first guess was that decoding was the cost. That
column adds up the time of all the worker threads. The renderer thread itself was about 7 ms late.
A Metal System Trace of the world's frame (`xctrace record --template 'Metal System Trace'`) showed the rest:

| from the start of the upload | a barrier pair per texture | one pair for the batch |
|---|---|---|
| Metal copy encoders | 706 | 2 |
| encoding the copies | 12.1 ms | 4.2 ms |
| first copy starts on the GPU | 11.1 ms | 4.2 ms |
| GPU done with the frame | 34.3 ms | 18.8 ms |

`FlushTextureUploads` recorded barrier, copy, barrier for each texture. MoltenVK ends its copy
encoder at every barrier, so each texture got an encoder of its own, and each one costs encoding, a
pass through the driver (11 ms for that command buffer) and a start and stop on the GPU.

## The change

One `vkCmdPipelineBarrier` with all the images, then all the copies, then one barrier. Nothing about
the copies themselves differs. A texture that is in the batch twice starts a new group, so its two
copies stay in order. `CZ_VK_TEX_BARRIER_EACH=1` is the control: a pair per texture.

Three alternated pairs, same binary (2026-12-26, M4 Pro, 30 fps, 720p):

| longest time on screen | the menu appears | the world appears |
|---|---|---|
| a pair per texture | 67, 67, 67 ms | 58, 58, 58 ms |
| one pair for the batch | 50, 50, 50 ms | 50, 42, 42 ms |

The title's own frame at the menu went from 50 ms to 33; at the world it was 33 in both.

Synchronization validation reported no hazard with 778 textures through the new path. The first
pictures of the world match the control's, but for the zombies, which stand elsewhere in every run.
Not measured on Windows or Linux: a driver that does not split its work at a barrier gains less.

## What is left of the frame

The world's frame is still 8 to 17 ms late: ten runs with the change gave 42 or 50 ms, never 33. The
renderer thread spends about 5 ms finishing the textures before the submit, 2.5 to 2.8 of it in
`vkUpdateDescriptorSets`, and the GPU takes 10 ms for the first pictures of a scene against 4 to 5
later.

**Kept, with no effect on screen:** freeing the source copies and decoded pixels took the renderer
thread 1.7 to 2.2 ms, and a worker now does it (`CZ_VK_TEX_FREE_INLINE=1` is the control). Three
alternated pairs: 50, 50, 42 ms without and 50, 42, 50 with, at the world.

**Tried and removed:**
- *One descriptor call for all the textures.* The driver charges about 3 us per descriptor, not per
  call: 2.4 ms in 8 writes.
- *Finishing and submitting in groups of 256 while the frame is recorded.* The workers catch up only
  as the recording ends, so no group was ready at the menu and one at the world.

**Not tried:** decoding during the loading screen. The title creates its streamed textures in
`sub_827CEE78`, and when that returns 1 the texture's header and pixels are written. But the draw
merges sampler state into the fetch constant, so the renderer's cache key is not known there, and
the memory can be moved (`sub_827CF710`) or freed and reused before the first draw. A wrong texture
is a worse defect than one late frame per loading screen. All of this was read in the code, not run.

**What transfers:** batch the barriers as well as the submits. The upload path had been batched into
one submit months before, and the cost had moved into the command buffer, where no CPU timer of
ours could see it.
