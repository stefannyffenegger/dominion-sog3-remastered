# Our ISO.R32 (the game logic) and the test-only ISO_shell.R32 (docs/STEP3A_ISO_DATA.md).
# Every source but the start-up (native.c, or the test shell's hooks.c)
set(ISO_SOURCES power.c view.c display.c loop.c screen.c unit.c action.c items.c damage.c combat.c commands.c sector.c relay.c idle.c cursor.c mouse.c recon.c records.c buttons.c popup.c click.c orders.c mapgen.c sound.c paths.c mapedit.c createmap.c scenario.c maptiles.c filelist.c tilelib.c aiglue.c sdl.c sdlexec.c sdcget.c events.c step.c netflags.c terrain.c aitasks.c aisquads.c tables.c healthbar.c radarmap.c exports.c status.c players.c intfwave.c misc.c eject.c prefs.c aibuild.c wndproc.c rubber.c plugin.c aitask1.c threatmap.c projectile.c weapons.c aiconds.c trig.c targets.c selmode.c orders2.c lineofsight.c walls.c vecscore.c aim.c movement.c pathsmooth.c vision.c shade.c aibase.c clut.c groups.c debugtime.c pathtable.c aislots.c unitorder.c unitinfo.c playerinfo.c buildinfo.c mining.c buildqueue.c buildtick.c wells.c sectors.c unitlists.c spriteinit.c engineinit.c engineexp.c unitcreate.c unitdelete.c objects.c objshow.c dispexp.c tilepos.c mainloop.c playerstate.c unittype.c unitai.c groupmove.c waypoints.c unitmove.c waypath.c pathstart.c unitface.c unitfind.c patrol.c spot.c carry.c squadlist.c squadnote.c squadtarget.c squaddefend.c unitthink.c pathinit.c pathfind.c pfhelp.c dlist.c unitcell.c patrolstep.c patrollegs.c legbox.c patroltick.c patrolend.c wallcross.c patrolblock.c patrolcells.c patrolveh.c patrolactive.c patrolcell.c patrolsoldier.c soldierway.c soldiercheck.c wallunits.c unitblocked.c unitrel.c popupinit.c popupconf.c popupshow.c popupitem.c pathlink.c pathappend.c pathrelease.c debugmarks.c unitstate.c vehstate.c unitrange.c unitfacing.c unitscan.c unitattack.c unitstand.c unitheal.c unitkeep.c unittarget.c unitsettarget.c ringinit.c ringbuild.c ringcell.c ringstart.c ringfind.c ringtest.c aicommand.c aidata.c aitables.c aiplayer.c aiactivate.c ailists.c aitick.c aitasklog.c ailogstate.c aigrouplog.c ailogplayer.c aievent.c aigroup.c pathoffset.c unitpose.c unitdelta.c unitlead.c unitstepto.c unitstepmove.c unitwalk.c unitbusy.c unitfollow.c pathnodes.c pathclear.c pathadvance.c structtick.c structshow.c structplace.c footprint.c posttick.c powericon.c tilemarks.c groundobj.c unitselectable.c aiorder.c airule.c mapsync.c netticks.c sellmarked.c netstart.c netupgrade.c netpath.c netkill.c netunitmsg.c netbatch.c netpathin.c netunitin.c netorderin.c netbatchin.c netsellin.c netstatein.c netboard.c netready.c netcargo.c netleave.c netping.c netrequest.c netreceive.c netsetup.c mappath.c rendezvous.c squadpick.c startpos.c playerset.c structcmd.c buildresults.c aitask2.c vehcargo.c flight.c aircraft.c sectorpath.c statelog.c bridgeadd.c unitcolor.c pathtrim.c unitboard.c boardact.c boarded.c squadmerge.c squadorders.c vehnode.c vehdraw.c patrolgeom.c unitaim.c mainplant.c structrepair.c structdamage.c plantexit.c repairicon.c structbuild.c scensave.c sdlsave.c netids.c netpause.c netchat.c netsmall.c nethandlers.c netexports.c tiletools.c cheats.c aifoot.c devinfo.c centretext.c msgbox.c textfmt.c pickat.c unitowner.c aihandlers.c effecthit.c drone.c selhandlers.c scoretable.c savegame.c smallexp.c shutdown.c virus.c unitenter.c editpath.c mapbitmap.c crt.c origlink.c skirmish.c netresume.c editor.c keys.c)
if(WIN32)
    set(ISO_ORIG_IMPLIB ${CMAKE_CURRENT_BINARY_DIR}/libiso_orig.a)
    add_custom_command(
        OUTPUT ${ISO_ORIG_IMPLIB}
        COMMAND ${CMAKE_DLLTOOL} -k -d ${CMAKE_CURRENT_SOURCE_DIR}/iso_orig.def -l ${ISO_ORIG_IMPLIB}
        DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/iso_orig.def)
    add_custom_target(iso_orig_implib DEPENDS ${ISO_ORIG_IMPLIB})

    # Import libraries for the functions the game logic calls in the engine and the other modules
    # (imports_*.def, used through imports.h).
    set(ISO_IMPORT_LIBS)
    foreach(m rtlib32 netplay bmpfont waveplay)
        set(lib ${CMAKE_CURRENT_BINARY_DIR}/libiso_imports_${m}.a)
        add_custom_command(
            OUTPUT ${lib}
            COMMAND ${CMAKE_DLLTOOL} -d ${CMAKE_CURRENT_SOURCE_DIR}/imports_${m}.def -l ${lib}
            DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/imports_${m}.def)
        list(APPEND ISO_IMPORT_LIBS ${lib})
    endforeach()
    add_custom_target(iso_imports DEPENDS ${ISO_IMPORT_LIBS})

    # Every source but the start-up, compiled once and linked into both builds.
    add_library(iso_objs OBJECT ${ISO_SOURCES} ${PROJECT_SOURCE_DIR}/src/common/minicrt.c)
    target_compile_options(iso_objs PRIVATE ${DOM_MODULE_FLAGS})
    target_link_libraries(iso_objs PRIVATE platform rtlib32)
    add_dependencies(iso_objs iso_imports)

    # ISO.R32: the game logic, none of the original's code runs (native.c); its data is mapped
    # from ISO_orig.dll.
    add_library(iso SHARED native.c iso_native.def $<TARGET_OBJECTS:iso_objs>)

    # ISO_shell.R32, test-only: the same code as a shell around the original (hooks.c), which the
    # engine loads instead when DOMINION_ISO_ORIGINAL is set, for the reference runs.
    add_library(iso_shell SHARED hooks.c crtcheck.c iso.def $<TARGET_OBJECTS:iso_objs>)
    add_dependencies(iso rtlib32_implib iso_imports)
    add_dependencies(iso_shell iso_orig_implib rtlib32_implib iso_imports)
    set_target_properties(iso PROPERTIES PREFIX "" OUTPUT_NAME "ISO" SUFFIX ".R32")
    set_target_properties(iso_shell PROPERTIES PREFIX "" OUTPUT_NAME "ISO_shell" SUFFIX ".R32")
    target_compile_options(iso PRIVATE ${DOM_MODULE_FLAGS})
    target_compile_options(iso_shell PRIVATE ${DOM_MODULE_FLAGS})
    # away from the original's preferred address (0x10000000) and from our Rtlib32.dll
    target_link_options(iso PRIVATE ${DOM_MODULE_LINK} -Wl,--image-base,0x61000000)
    target_link_options(iso_shell PRIVATE ${DOM_MODULE_LINK} -Wl,--image-base,0x61000000)
    target_link_libraries(iso PRIVATE platform rtlib32 ${ISO_IMPORT_LIBS} kernel32 user32 gdi32 winmm gcc)
    target_link_libraries(iso_shell PRIVATE platform rtlib32 ${ISO_ORIG_IMPLIB} ${ISO_IMPORT_LIBS} kernel32 user32 gdi32 winmm gcc)
else()
    dom_native_module(iso ${CMAKE_CURRENT_SOURCE_DIR}/iso_native.def SOURCES ${ISO_SOURCES} native.c
                      DEPS Rtlib32.dll BmpFont.r32 NETPLAY.R32 WAVEPLAY.R32
                      IMPORT_TABLES ${CMAKE_CURRENT_SOURCE_DIR}/imports_rtlib32.def ${CMAKE_CURRENT_SOURCE_DIR}/imports_netplay.def
                                    ${CMAKE_CURRENT_SOURCE_DIR}/imports_bmpfont.def ${CMAKE_CURRENT_SOURCE_DIR}/imports_waveplay.def)
endif()
