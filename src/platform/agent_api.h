#ifndef PLATFORM_AGENT_API_H
#define PLATFORM_AGENT_API_H

/**
 * Imperium agent API: a local TCP command channel that lets a test tool (for example an MCP server)
 * read the game state and drive the game. Only compiled with the CMake option IMPERIUM_AGENT_API.
 *
 * The game listens on 127.0.0.1, port AUGUSTUS_AGENT_PORT (default 47800). Each request is one line
 * of text ("command arg1 arg2"), each answer is one line of JSON.
 */

/** Opens the listening socket. Call once after the game has been initialised. */
void agent_api_init(void);

/** Handles requests. Call once per frame, after the frame has been drawn. */
void agent_api_update(void);

/** Closes all sockets. */
void agent_api_shutdown(void);

#endif // PLATFORM_AGENT_API_H
