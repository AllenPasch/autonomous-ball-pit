# Root context is autonomous-ball-pit. Supply a filtered "wheels" build context.
ARG ROS_IMAGE=ros:lyrical-ros-base
FROM ${ROS_IMAGE} AS ros
RUN if ! test -f /opt/ros/lyrical/share/nav2_collision_monitor/package.xml; then \
    apt-get update && apt-get install -y --no-install-recommends \
    'ros-lyrical-nav2-collision-monitor=1.5.3-*' 'ros-lyrical-nav2-lifecycle-manager=1.5.3-*' \
    ros-lyrical-tf2-ros-py ros-lyrical-ros2run; fi
RUN test "$(uname -m)" = aarch64 && grep -q '^VERSION_ID="26.04"' /etc/os-release && \
    for n in collision_monitor lifecycle_manager; do grep -q '<version>1.5.3</version>' /opt/ros/lyrical/share/nav2_$n/package.xml || exit 1; done
FROM ros AS build
SHELL ["/bin/bash","-c"]
RUN if ! command -v g++; then \
    sed -i 's|http://ports.ubuntu.com|https://ports.ubuntu.com|g' /etc/apt/sources.list.d/ubuntu.sources && \
    apt-get update -o Dir::Etc::sourcelist=sources.list.d/ubuntu.sources -o Dir::Etc::sourceparts=- && \
    apt-get install -y --no-install-recommends g++ make cmake; fi
WORKDIR /work
COPY --from=wheels Inc/ball_pit_*.h /wheel/Inc/
COPY --from=wheels Src/ball_pit_wheel_limits.c tests/stopping_samples.c /wheel/
RUN gcc -I/wheel/Inc -O3 /wheel/*.c -o /tmp/generate && /tmp/generate >/tmp/stops.txt
COPY shared/ shared/
COPY sonar/include/ sonar/include/
COPY esp32/lib/ballpit/src/ esp32/lib/ballpit/src/
COPY pi/package.xml pi/CMakeLists.txt pi/
COPY pi/config pi/config
COPY pi/launch pi/launch
COPY pi/include pi/include
COPY pi/src pi/src
RUN source /opt/ros/lyrical/setup.bash && cmake -S pi -B /build -DCMAKE_BUILD_TYPE=Release -DWHEELS=/wheel -DSTOPS=/tmp/stops.txt -DCMAKE_INSTALL_PREFIX=/opt/assist && cmake --build /build -j3 && cmake --install /build
RUN cd /opt/assist/share/ball_pit_assist/config && sha256sum stops.txt >stops.sha256
FROM ros AS runtime
COPY --from=build /opt/assist /opt/assist
ENTRYPOINT ["/bin/bash","-c","source /opt/ros/lyrical/setup.bash && source /opt/assist/share/ball_pit_assist/local_setup.bash && exec \"$@\"","--"]
CMD ["ros2","launch","ball_pit_assist","assist.launch.py"]
FROM build AS test
COPY --from=wheels legacy/ /legacy/
COPY pi/test pi/test
RUN gcc -O2 -shared -fPIC -I/legacy /legacy/ball_pit_wheel_limits.c pi/test/wall_wheels.c -o /tmp/wall_wheels.so && \
    gcc -O2 -shared -fPIC -I/wheel/Inc /wheel/ball_pit_wheel_limits.c pi/test/assisted_wheels.c -o /tmp/paired.so && \
    g++ -std=c++20 -O2 -Ipi/include -Iesp32/lib/ballpit/src -I/wheel/Inc pi/test/test_manual_control.cpp /build/libmanual.a -o /tmp/test_manual
ENTRYPOINT ["/bin/bash","-c","source /opt/ros/lyrical/setup.bash && source /opt/assist/share/ball_pit_assist/local_setup.bash && exec \"$@\"","--"]
CMD ["bash","pi/test/integration.sh"]
